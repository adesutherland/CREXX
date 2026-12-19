# Check the installer on a second Mac

Use a Mac with Apple Silicon and macOS 26 or later. Test with a normal user account and an administrator available for Installer. Use a fresh project folder. Keep your existing work and security settings.

1. **Check the download.** Record the output of `sw_vers -productVersion` and `uname -m`. Open the notarised package in Finder. If Gatekeeper blocks it, stop and report the exact message. Do not override the warning.
2. **Check the command.** After installation, open a new Terminal. Run `pkgutil --pkg-info org.crexx.diagram`, `/usr/local/bin/crexx-diagram --version` and `/usr/local/bin/crexx-diagram doctor`. The receipt and command should agree on the version. The health check should say Ready.
3. **Check the skill.** Run `/usr/local/bin/crexx-diagram init ~/Desktop/Booking --example Booking`. Open the new folder in Codex and start a fresh chat without copying a skill into your account. Use the prompt below. Note whether Codex discovers the skill and command on its own.
4. **Check the result.** In the original and repaired models every declared route to save passes through the availability check. The broken model allows a direct route from review to save. Check that Codex shows the bypass and identifies the evidence missing from the original coverage matrix. Inspect the exported pictures at 640 pixels.
5. **Check your work survives.** Save a change in the copied project. Reinstall the same package, then try the next version when available. Check the active version, the edit and any personal settings or skills. A reinstall checks same-version behaviour. Check an actual upgrade separately.
6. **Check removal on the test Mac.** Have an administrator review the files listed by `pkgutil --files org.crexx.diagram` and remove only the installation's launcher, version link and owned versions. Verify that the command is gone and your project, settings and any personal skills remain. Removing the receipt alone does not uninstall the files.

## Prompt for a fresh Codex chat

> Can someone save this room booking without checking whether the slot is still free? Compare the original, broken and repaired models using the project tools. Show the evidence for each answer. What is missing from the verification coverage? Draw the polished screen flow, wireframe, requirement trace and coverage matrix. Inspect them and show me the four PNGs at 640 pixels.

Please report the Mac version, package version, the first failing step if any and the message you saw. Leave out account details and credentials.
