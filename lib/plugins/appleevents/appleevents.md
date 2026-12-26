# Talking to Mac applications with cREXX

\index{Apple Events}
\index{ADDRESS!Apple Events}
\index{Keynote!creating a presentation}

Suppose you have a list of topics for a talk. You would like one Keynote
slide for each topic, with the title already in place. You can let cREXX
work through the list and ask Keynote to make the slides. Afterwards you
can open the presentation and edit the text just as if you had typed it.

We will start with a smaller question. How many presentations does Keynote
have open? Once we can ask that question and read the answer, we will pass
some text to Keynote, make a presentation and check what was saved.

## Get ready

\index{rxappleevents!building the package}

You need a Mac with Keynote for the exercises. Either the original edition
or Creator Studio will do. Apple Events comes with the normal macOS build
of cREXX. If you already have that build installed, open Terminal and
check that the shell can find it.

```sh
command -v crexx
```

You should see a path ending in `bin/crexx`. If you are building from
source, follow the [build instructions](README.md#build-and-run) first.
For the exercises, change to `lib/plugins/appleevents` in the source tree
so you can use the examples supplied with the package.

```sh
cd lib/plugins/appleevents
crexx -l rxappleevents_address tests/smoke.crexx
```

Look for `Provider smoke passed`. This checks that cREXX can load the
package without opening a presentation. The option `-l rxappleevents_address`
loads the library that understands Apple Events. Keep this option when
you run your own programs.

## Ask Keynote a question

\index{ADDRESS!KEYNOTE}
\index{OUTPUT!capturing a reply}
\index{RC!checking an Apple Events command}

Save the following program as a plain text file called `howmany.crexx`
in the current directory.

```rexx
options levelg comments_dash

total = .string
address keynote "count documents" output total
if rc <> 0 then do
  say addresscall("keynote", "error")
  return 1
end
say "Open presentations" total
return 0
```

Run it from Terminal.

```sh
crexx -l rxappleevents_address howmany.crexx
```

\index{macOS!Automation permissions}

The first time you do this, macOS may ask whether the application running
your program can control Keynote. If you recognise the request, allow it
to continue. You can review this permission under **System Settings →
Privacy & Security → Automation**. The host listed there may be Terminal.

With two presentations open you should see the following line.

```text
Open presentations 2
```

Try opening one more presentation in the same edition of Keynote and run
the program again. The count should increase by one.

Read the command from left to right.

| Part | Meaning |
| --- | --- |
| `address` | Send a command to a named environment. |
| `keynote` | Use the environment that talks to Keynote. |
| `"count documents"` | Give Keynote this AppleScript instruction. |
| `output total` | Put the reply in the cREXX variable `total`. |

The first line selects Level G and allows comments beginning with `--`.
The declaration `total = .string` gives the reply a place to go. A string
destination **appends** the next reply to what is already there.
Set `total = ""` before another query if you want to replace the old count.

There are two answers to keep apart. The variable `rc` tells you whether
the command succeeded. The variable `total` tells you how many documents
Keynote counted. With no presentations open, both can legitimately be zero.

## Choose an application and edition

\index{Apple Events!application aliases}
\index{Keynote!Classic and Creator Studio}
\index{Pages!ADDRESS environments}
\index{Numbers!ADDRESS environments}

An *alias* is a short name for an application. If you have both editions
installed, you may be looking at a presentation in Creator Studio while
your program counts documents in the original Keynote. Pick the column
that matches the application you want to control.

| Application | Automatic | Original edition | Creator Studio |
| --- | --- | --- | --- |
| Keynote | `KEYNOTE` | `KEYNOTECLASSIC` | `KEYNOTESTUDIO` |
| Pages | `PAGES` | `PAGESCLASSIC` | `PAGESSTUDIO` |
| Numbers | `NUMBERS` | `NUMBERSCLASSIC` | `NUMBERSSTUDIO` |

Automatic selection tries the original edition first, then Creator Studio,
then the application name. An explicit edition must be available. The
package will never silently switch an explicit request to the other edition.

To count Creator Studio presentations, change **both** occurrences of
`keynote` in `howmany.crexx` to `keynotestudio`. Each alias keeps its own
commands and answers. To see which application answered, put this line
just before `return 0` in the modified program.

```rexx
say addresscall("keynotestudio", "bundleid")
```

The *bundle identifier* is the name macOS uses to identify an application.
For Creator Studio you should see `com.apple.Keynote`. The original edition
uses `com.apple.iWork.Keynote`.

## Pass text from cREXX to AppleScript

\index{AppleScript!passing text arguments}
\index{Apple Events!variable binding}

The quoted command is AppleScript. The surrounding program is cREXX.
Use `${name}` in the command to pass the contents of a cREXX variable
across that boundary. Try this small program as `greeting.crexx`.

```rexx
options levelg comments_dash

heading = 'René says "Welcome"'
reply = .string
address keynote "return ${heading}" output reply
if rc <> 0 then do
  say addresscall("keynote", "error")
  return 1
end
say reply
return 0
```

Run `crexx -l rxappleevents_address greeting.crexx`. You should get back
`René says "Welcome"`, including the quotation marks. Here `return` inside
the command sends text back from AppleScript. The last `return 0` ends
the cREXX program successfully.

The package passes the value as a text argument. You do not have to escape
the quotation marks in the heading for AppleScript. Keep the placeholder
outside AppleScript string literals. Putting it inside an AppleScript
string would give you the literal characters `${heading}`.

Always give a variable a value before using it. Level G can supply an
uninitialised variable's own name as text. Use trusted AppleScript commands
and pass titles, names and file paths as data.

## Send several lines together

\index{Apple Events!batches}
\index{BEGIN!Apple Events}
\index{EXECUTE!Apple Events}
\index{CANCEL!Apple Events}

Suppose one line creates a presentation and the next line gives it a
title. The second line needs a way to refer to the document created by
the first. Each ordinary command runs a separate script. A *batch* lets
several lines run as one script and share AppleScript variables.

![A batch starts with BEGIN. After queuing lines, EXECUTE runs them and CANCEL discards them.](figures/batch.png)

Try the following program as `topics.crexx`. It builds a short list of
topics without creating a document.

```rexx
options levelg comments_dash

reply = .string
address keynote "BEGIN"
if rc <> 0 then return 1

topic = "Compiler"
address keynote "set firstTopic to ${topic}"
if rc <> 0 then return cancel_batch()

topic = "Assembler"
address keynote 'return firstTopic & " and " & ${topic}'
if rc <> 0 then return cancel_batch()

address keynote "EXECUTE" output reply
if rc <> 0 then do
  say addresscall("keynote", "error")
  return 1
end
say reply
return 0

cancel_batch: procedure = .int
  message = addresscall("keynote", "error")
  address keynote "CANCEL"
  say message
  return 1
```

Run `crexx -l rxappleevents_address topics.crexx`. Before you look at the answer, consider
what happens when the program assigns a second value to `topic`.

```text
Compiler and Assembler
```

Each line captures the value of `topic` when you queue it. The first
line captured `Compiler` before the assignment changed it to `Assembler`.
The AppleScript variable `firstTopic` lives for the duration of the batch.
The `&` characters join the pieces of text in AppleScript.

Notice where `output reply` appears. The queued lines have no reply yet.
It is `EXECUTE` that runs them. Keep the explicit `address keynote` on
each line so the compiler can tell where one command ends and another begins.

If a line fails to queue, `cancel_batch` saves the diagnostic before
`CANCEL` replaces it. Once a valid batch starts executing, it is consumed
even if the script fails. Cancelling cannot undo a change already made in
Keynote.

## Make your first presentation

\index{Keynote!saving a presentation}
\index{Keynote!editable slide text}

The package includes a complete [two-slide example](examples/keynote.crexx).
Run it with a new filename in a directory you control. The following
command assumes that your Documents directory exists.

```sh
crexx -l rxappleevents_address examples/keynote.crexx -args \
  "$HOME/Documents/My first talk.key"
```

The `-args` option passes the remaining arguments to your program.
The shell expands `$HOME` to your home directory. The quotation marks
keep the spaces in the filename together. The example requires an absolute path. The example refuses an existing
file or directory. Pick a fresh name for each run.

Look for `Slides saved 2`. The example leaves the new presentation open.
The pictures below are exports of the two slides created by the example.
Your theme may give them a different appearance.

![The first slide has the project title and author in separate editable text items.](figures/keynote-1.png)

Click the title on the first slide. You can edit the words in Keynote.
The program obtained a reference to its own new document with this line.

```rexx
address keynote "set deckRef to make new document"
```

Inside `tell deckRef`, the script sets the title and body of the first
slide. It then adds a slide at the end and gives it the second title.

![The second slide shows the three topics in its title.](figures/keynote-2.png)

The example saves `deckRef` by name. This matters when another presentation
is open. The document you want to save is the one you created, even if a
different window comes to the front.

To check the saved file automatically, run the example again with a fresh
path and the optional verification argument.

```sh
crexx -l rxappleevents_address examples/keynote.crexx -args \
  "$HOME/Documents/Checked talk.key" --verify
```

This time the program closes its new presentation, reopens it, reads both
titles and the author from the slide objects, checks the slide count and
closes the verified presentation. The saved file remains on disk.

### Turn a list into slides

\index{Keynote!generating slides in a loop}

Run `crexx -l rxappleevents_address examples/loop.crexx`. The [loop example](examples/loop.crexx)
leaves a new, unsaved presentation open. Its five titles come from this
line inside a cREXX loop.

```rexx
title = word("rxc rxas rxvm RXPA LLVM", i)
```

On the first pass, `i` is 1 and `word` picks `rxc`. The script uses the
first slide that Keynote supplied with the new document. Each later pass
adds one slide. The batch captures each title separately, just as it
captured the two topics in the previous exercise.

Try changing the five words to `Welcome Goals Design Results Questions`
in a copy of the example. Keep five words for now. If you later change
the number of topics, also change the loop limit and the final check on
the slide count.

## Talk to another scriptable application

\index{ADDRESS!APPLEEVENTS}
\index{Apple Events!bundle identifiers}
\index{Finder!querying the application name}

Use the general `APPLEEVENTS` environment for an application without a
built-in alias. The first command selects the application. Later commands
use that selection until you change it. Save this example as `finder.crexx`
and run `crexx -l rxappleevents_address finder.crexx`.

```rexx
options levelg comments_dash

appName = .string
address appleevents "APPLICATION ID com.apple.finder"
if rc == 0 then address appleevents "get name" output appName
if rc <> 0 then do
  say addresscall("appleevents", "error")
  return 1
end
say appName
return 0
```

Finder should return its name. You can also select an application by
display name, for example `address appleevents "APPLICATION Keynote"`.
Use a bundle identifier if the name is ambiguous. A failed selection
leaves the previous target in place, so always check `rc` before sending
another command.

The words a program understands depend on its AppleScript dictionary.
In Script Editor, choose **File → Open Dictionary** and select the
application. Look for its commands and the properties of its objects.
For example, a Keynote document has slides, whereas a Numbers document
has sheets.

## When a command fails

\index{addresscall!diagnostics}
\index{Apple Events!troubleshooting}

Read the diagnostic from the same environment that received the command.
Do this before issuing another command. You can ask for more than one
detail without losing the original error.

```rexx
say addresscall("keynote", "status")
say addresscall("keynote", "error")
```

| RC | What to check |
| --- | --- |
| `-128` | The operation was cancelled by the user (`ERROR`). |
| `-1708` | The target application did not handle the event (`ERROR`). Check its Script Editor dictionary. |
| `-1712` | The event timed out (`FAILURE`). Check the document before trying again. The application may already have made the change. |
| `-1728` | The requested slide, document, or object could not be found (`ERROR`). |
| `-1743` | Check Automation permission for the host and the intended application (`FAILURE`). |
| `-30001` | Check the order of `BEGIN`, `EXECUTE` and `CANCEL` (`FAILURE`). Use the same alias throughout. |
| `-30002` | Check the spelling and initial value of each placeholder (`FAILURE`). Cancel an invalid batch before starting over. |
| `-30003` | The script returned an object or collection (`ERROR`). End the batch with a simple value such as `return count of slides of deckRef`. |
| `-30004` | AppleScript reported an unspecified compile or runtime error (`ERROR`). Check `addresscall(env, "error")`. |
| `-30005` | Apple Events must run on the macOS main thread (`FAILURE`). |
| `-30006` | Check the installed edition and bundle identifier (`FAILURE`). For a batch, also check that the commands went to the same environment. |

If a script creates a document and then reports an unsupported reply,
look in Keynote before running it again. The document may already exist.
Returning a count or a title at the end of the script gives cREXX a value
it can display and gives you a way to check the work.
