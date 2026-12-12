# Your first five minutes with cREXX Diagram

You need an Apple Silicon Mac running macOS 26 or later, permission to install a system package and Codex for the guided exercise. Drawing and inspection work offline. Codex uses its own connection. The installer includes the diagram runtime, examples and project skills. You can leave Python, Homebrew and developer tools off the Mac.

## Draw the first arrow

Open the approved installer in Finder and follow the prompts. If macOS stops the installation, report the message. Keep the Mac’s security settings in place.

In Terminal, run these commands. Choose a fresh folder name if you already have a folder called Referral.

```sh
/usr/local/bin/crexx-diagram doctor
/usr/local/bin/crexx-diagram init ~/Desktop/Referral
cd ~/Desktop/Referral
/usr/local/bin/crexx-diagram draw first.diagram first
/usr/local/bin/crexx-diagram export first first.png --width 640
open first.png
```

Open `first.diagram` alongside the image. Edit a label and draw again to a new directory. The drawing directory holds the SVG, measured geometry and a record of the selected source. Edit the source to change the picture.

## Try a case in Codex

Make a writable project from the fictional Clinic example.

```sh
/usr/local/bin/crexx-diagram init ~/Desktop/Clinic --example Clinic
```

Open the new **Clinic** folder as a project in Codex and start a fresh chat. The project includes skills under `.agents/skills`. If Codex cannot find the command, give it the full path `/usr/local/bin/crexx-diagram`. Try this request.

> Use the crexx-diagram-alpha skill. Read service-notes.md. Can the desk assign a ride without confirming pickup? Compare current practice with the proposal. Cite the path and the source lines. Draw the overview and a detail that shows what the overview leaves out. Inspect both and show me the PNGs at 640 pixels. Keep the editable sources.

**Check the answer.** Every path to assignment in the current model passes through confirmation. The draft adds a direct route for repeat riders. A model can show that route exists. The desk lead still needs to say how staff detect a change to the pickup point.

Read the project README for the full exercise. Run `crexx-diagram guide workflow` for the review method, `crexx-diagram config explain` to see the active preferences and `crexx-diagram capabilities --json` to see the installed views. Run commands from the project root.

## Explore a different question

Use `init NEW_FOLDER --example NAME` with a new folder for each example.

| Name | Question to try |
| --- | --- |
| Referral | What changes when the proposed shortcut is added? |
| Clinic | Which case can skip confirmation, and which drawing shows it? |
| Shop | Who publishes a completed order and where does it go? |
| Booking | Can a room be saved before availability is checked? |
| Graph-proofs | Can a document be released without review? |
| Palette | How does a cache miss change the order of messages? |

The project skills are enough for this exercise. To make the diagram skill available in other Codex projects, optionally run `/usr/local/bin/crexx-diagram skills install --host codex` and start a fresh chat. The command refuses to replace an existing copy. Keep local changes when updating it.

The installer owns the command under `/usr/local/bin` and versioned files under `/usr/local/libexec/crexx-diagram`. An update switches the active version. Your projects and optional personal skill are separate copies. Ask the person who installed the package to remove it if needed. Keep project folders you want to use again.
