"""Write and verify an uncompressed MSIX when the Windows SDK is unavailable."""
from base64 import b64encode
from hashlib import sha256
from struct import unpack
from xml.etree import ElementTree as ET
from zipfile import ZipFile, ZipInfo, ZIP_STORED

BLOCK_MAP = "AppxBlockMap.xml"
CONTENT_TYPES = "[Content_Types].xml"
BLOCK_NS = "http://schemas.microsoft.com/appx/2010/blockmap"
BLOCK_V4 = "http://schemas.microsoft.com/appx/2021/blockmap"
OPC_NS = "http://schemas.openxmlformats.org/package/2006/content-types"
SHA256_URI = "http://www.w3.org/2001/04/xmlenc#sha256"
BLOCK_SIZE = 65536

DEFAULTS = {
    "png": "image/png", "exe": "application/x-msdownload", "md": "application/octet-stream",
    "xml": "application/vnd.ms-appx.manifest+xml",
}
OVERRIDES = {
    "/LICENSE": "application/octet-stream", "/AppxBlockMap.xml": "application/vnd.ms-appx.blockmap+xml",
}


def block_hash(data):
    return b64encode(sha256(data).digest()).decode("ascii")


def chunks(data):
    return [data[i:i + BLOCK_SIZE] for i in range(0, len(data), BLOCK_SIZE)]


def pack(stage, target):
    blockmap = ET.Element("BlockMap", {"xmlns": BLOCK_NS, "xmlns:b4": BLOCK_V4,
                                     "IgnorableNamespaces": "b4", "HashMethod": SHA256_URI})
    types = ET.Element("Types", {"xmlns": OPC_NS})
    for extension, content_type in DEFAULTS.items():
        ET.SubElement(types, "Default", Extension=extension, ContentType=content_type)
    for path, content_type in OVERRIDES.items():
        ET.SubElement(types, "Override", PartName=path, ContentType=content_type)

    def write_member(name, data):
        entry = ZipInfo(name)
        entry.create_system = 0  # DOS attributes, as in MakeAppx.
        entry.external_attr = 0x20
        archive.writestr(entry, data)
        return entry

    with ZipFile(target, "w", compression=ZIP_STORED, allowZip64=False) as archive:
        for path in sorted(stage.rglob("*")):
            if not path.is_file():
                continue
            name = path.relative_to(stage).as_posix()
            data = path.read_bytes()
            entry = write_member(name, data)
            file = ET.SubElement(blockmap, "File", Name=name.replace("/", "\\"),
                                 Size=str(len(data)), LfhSize=str(len(entry.FileHeader())))
            for chunk in chunks(data):
                ET.SubElement(file, "Block", Hash=block_hash(chunk))
            if len(data) > BLOCK_SIZE:
                ET.SubElement(file, "b4:FileHash", Hash=block_hash(data))
        write_member(BLOCK_MAP, ET.tostring(blockmap, encoding="utf-8", xml_declaration=True))
        write_member(CONTENT_TYPES, ET.tostring(types, encoding="utf-8", xml_declaration=True))


def verify_blocks(path):
    """Check uncompressed block digests and ZIP local-header sizes, including SDK-built packages."""
    with ZipFile(path) as archive, path.open("rb") as file:
        blockmap = ET.fromstring(archive.read(BLOCK_MAP))
        if blockmap.get("HashMethod") != SHA256_URI:
            raise ValueError("MSIX requires a SHA-256 block map")
        mapped = set()
        for part in blockmap.findall(f"{{{BLOCK_NS}}}File"):
            name = part.attrib["Name"].replace("\\", "/")
            entry = archive.getinfo(name)
            data = archive.read(entry)
            file.seek(entry.header_offset + 26)
            header_size = 30 + sum(unpack("<HH", file.read(4)))
            blocks = part.findall(f"{{{BLOCK_NS}}}Block")
            expected = [block_hash(chunk) for chunk in chunks(data)]
            if (name in mapped or int(part.attrib["Size"]) != len(data) or
                int(part.attrib["LfhSize"]) != header_size or [block.get("Hash") for block in blocks] != expected):
                raise ValueError(f"Invalid block map for {name}")
            full = part.find(f"{{{BLOCK_V4}}}FileHash")
            if full is not None and full.get("Hash") != block_hash(data):
                raise ValueError(f"Invalid whole-file hash for {name}")
            mapped.add(name)
        if mapped != set(archive.namelist()) - {BLOCK_MAP, CONTENT_TYPES}:
            raise ValueError("Block map entries do not match the MSIX payload")
        types = ET.fromstring(archive.read(CONTENT_TYPES))
        if types.tag != f"{{{OPC_NS}}}Types":
            raise ValueError("Invalid MSIX content types")
