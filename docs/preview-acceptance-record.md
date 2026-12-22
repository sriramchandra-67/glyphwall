# Windows preview: exact-installer acceptance record

Copy this template for each candidate. **Template status: NOT RUN.** An Actions build, a VM test, or a recording of a different installer does not establish a pass on physical hardware. See the [desktop procedure](windows-acceptance.md) and [release process](windows-release.md).

| Identify the candidate | Value |
| --- | --- |
| Test date (UTC), tag, full source commit | Not recorded |
| Actions run URL and attempt; installer filename | Not recorded |
| Expected SHA-256 (from that run) | Not recorded |
| SHA-256 measured on the Windows test host | Not recorded |
| Physical Windows 11 x64 build; GPU, driver, OpenGL version | Not recorded |
| Monitor count, resolution, scaling; previous app version | Not recorded |

Before installing, run `Get-FileHash -Algorithm SHA256 -LiteralPath '.\<installer>.exe'` in PowerShell against the downloaded file. Compare all 64 hex digits with the checksum from the recorded build. If they differ, stop; do not install or publish the candidate.

| Check on the same physical machine, in order | Result | Observation / evidence |
| --- | --- | --- |
| In a test account, install v1.0.2 and record a known setting and a test media file. | NOT RUN | |
| Upgrade in place using the verified candidate; confirm the displayed version, a single installed app entry, and the recorded setting. | NOT RUN | |
| Open the installed source notice and compare its Glyphfall commit with the full commit above. | NOT RUN | |
| Apply an original looping video, close the picker, then open a harmless desktop icon. Playback continues behind the icons; the desktop receives the click. | NOT RUN | |
| Restart Windows Explorer while playing. Record whether the desktop and wallpaper recover, whether manual action is needed, and any focus change. | NOT RUN | |
| Stop the wallpaper; confirm playback ends and the previous desktop background returns. | NOT RUN | |
| Uninstall; confirm the app is removed and the user's original media remains. Record settings retention or removal separately. | NOT RUN | |

Use **PASS**, **FAIL**, or **NOT RUN** per row. For a failure, record the expected and observed result; for a skipped test, explain why. Link one **uncut** recording of Apply → close picker → open icon → Stop → restored background. Use your own or redistribution-cleared media and a clean test desktop without personal information. Record unresolved failures or missing evidence before deciding whether to publish.
