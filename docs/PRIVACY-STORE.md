# EdgeIsland privacy policy — Microsoft Store edition

EdgeIsland processes data locally on the current Windows user's device. The app does not initiate network requests, require an account, contain ads or telemetry, or upload crash reports. Microsoft Store handles installation, updates and removal under Microsoft's own privacy terms.

- Media session titles, artists, artwork, duration and playback state are read from Windows to display and control the selected media session. They are retained in memory only.
- The foreground process image path is used to obtain the app name and display the current usage duration.
- EdgeIsland displays and changes the default playback device's or selected player's volume and mute state. It uses Windows app identities and audio process names to find the player. Those identifiers are held in memory. EdgeIsland uses no microphone or audio sample recording.
- CPU, physical memory, disk activity, power and battery readings are displayed locally. Recent CPU samples are held in memory.
- Display, position, language, interaction, sound, power-saving, music clock, stats badge, countdown, focus, and alarm preferences are saved in the current user's app registry settings. Countdown and focus deadlines and alarm schedules are retained across launches. The stopwatch and EdgeIsland's own notification history are kept in memory.
- **Windows alerts are optional and off by default.** If you enable them and grant Windows' notification permission, EdgeIsland reads the app name, notification title and preview, notification ID, and creation time from Windows' current app notifications. These data and EdgeIsland's read markers stay in memory. Reading or marking a message in EdgeIsland leaves it in Windows' notification center. Turn off Windows alerts in EdgeIsland or revoke access in Windows privacy settings.
- Optional startup at Windows sign-in is disabled by default. The Store edition uses Windows StartupTask, which can be controlled from EdgeIsland or Windows Startup settings. It respects decisions made by the user or administrator. Windows manages package-specific data and startup registration on uninstall.

No personal data is sold or transmitted by the application. Windows, media players, and Microsoft Store operate under their own privacy policies. For questions, use [GitHub Issues](https://github.com/TsangGaming/EdgeIsland/issues); avoid sharing private media titles, usernames or file paths publicly.
