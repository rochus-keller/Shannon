## Welcome to the Shannon algorithmic composition environment

Shannon is an environment for algorithmic composition of symbolic music. It is a result of a journey which started many years ago, and reflects both my [background as a musician](https://rochus-keller.ch/?cat=3) having used all kinds of algorithms and tools over the years (such as [Common Music](https://commonmusic.sourceforge.net/), [Nyquist](https://sourceforge.net/projects/nyquist/), Pure Data, ChucK, SuperCollider, etc.), and as a software engineer implementing programming languages and compilers. It is also the continuation of the [Kanon algorithmic composition language](https://github.com/rochus-keller/MusicTools/tree/Kanon/Kanon) project, which is now part of Shannon.

The environment is called "Shannon" as a complementary reminiscence to "Nyquist"; but the name also supports the focus of the language and environment on symbolic music (in contrast to the audio synthesis focus of Nyquist and other environments). Shannon works with what is to be played and the rules that generate it, independently of how it will sound. 
[Claude Shannon](https://en.wikipedia.org/wiki/Claude_Shannon) was the "father of information theory"; in his 1948 paper, he explicitly distinguished a message from the signal used to represent it. In a similar way, symbolic music (i.e. the pure representation of notes, durations and dynamics over time) can be distinguished from the specific sounds of the instruments on which the music is played. In this respect, Shannon is a "spiritual successor" of Rick Taube's (original, Lisp based) Common Music environment, which he e.g. describes in his well-known 2004 book "Notes from the Metalevel".

As Common Music and Nyquist use Lisp and SAL, Shannon uses Kanon. A musical piece in the Shannon environment is a program written in Kanon, a small statically typed language in the [Oberon family](https://github.com/rochus-keller/oberon/). The program describes processes that run in logical time and emit notes; the Shannon engine schedules these processes, renders the resulting events with a [soundfont](https://en.wikipedia.org/wiki/SoundFont), sends them to a MIDI port or writes them to a Standard MIDI File. The name "Kanon" was originally an abbreviation for the German "Komposition mit algorithmischer Notation in Oberon" ("Composition with Algorithmic Notation in Oberon" in English); I continue to use the German spelling instead of "canon", to distinguish it from the many other uses of the English word.

Kanon is my most recent design in the line of my Oberon derived languages; other examples are [Oberon+](https://github.com/rochus-keller/oberon/), [Luon](https://github.com/rochus-keller/luon/) and [Micron](https://github.com/rochus-keller/micron/). The project also gave me the opportunity to explore LuaJIT's support for synchronous programming and coroutines on my way to my [Simula compiler](https://github.com/rochus-keller/simula/).

### Documentation

A [specification of the Kanon language and standard library](https://github.com/rochus-keller/Shannon/blob/master/docs/The_Kanon_Algorithmic_Composition_Language.adoc) is available
([or in PDF format](http://software.rochus-keller.ch/The_Kanon_Algorithmic_Composition_Language.pdf)).
It includes a detailed chapter about the lineage of the implemented ideas with literature references. In a section below is a summary. 

Here is [a Primer of Kanon and Shannon](https://github.com/rochus-keller/Shannon/blob/master/docs/A_Primer_of_Kanon_and_Shannon.adoc) 
which gets you from the download to your own pieces ([or in PDF format](http://software.rochus-keller.ch/The_Kanon_and_Shannon_Primer.pdf)).

There is also [a description of the project file format](https://github.com/rochus-keller/Shannon/blob/master/docs/Shannon_project_file_format.adoc). 

Extra documentation for the tools and more tutorials are work in progress.

### Examples

There are many working examples in the [examples subdirectory](https://github.com/rochus-keller/Shannon/tree/master/examples). Some are migrated from Common Music, and some are my own implementations and compositions. See below for recompiled versions to run them yourself. 

As a demonstration, my [DiatonicPitchFields](https://github.com/rochus-keller/Shannon/blob/master/examples/preludes/DiatonicPitchFields.kan) composition runs as a permanent stream and [can be listened to in the browser](http://ov-0cc378.infomaniak.ch:8000/kanon_eternal_piano.mp3). It uses the `shannon` tool with the `-w` option; the WAV stream is real-time encoded to MP3 with FFMPEG and sent to the Icecast2 server.

Most examples require a General Midi, Grand Piano and/or Marimba soundfont. I'm using the [FluidR3_GM.sf2](https://musical-artifacts.com/artifacts/738), the [Chateau Grand Lite-v1.0.sf2](https://amostralab.com/biblioteca/piano/chateau-grand-lite-v1-0) piano and the [Versilian_Studios_Marimba.sf2](https://musical-artifacts.com/artifacts/2309) marimba. Any SF2 and SF3 soundfont should work.
A tiny piano soundfont is directly compiled into the `shannon` executable, so a piece immediately sounds without an extra soundfont.

Here are a few code samples (i.e. scores).

#### A complete Kanon module in modern notation
```text
module Hello
  var lead: voice
begin
  print("Hello")
  lead := hire("Piano")
  with part = lead do
    play({ d4 e c <c g })
  end
  wait(1n)
end Hello
```

#### The same Kanon module in original Oberon notation
```text
MODULE Hello;
  VAR lead: voice;
BEGIN
  PRINT("Hello");
  lead := HIRE("Piano");
  WITH part = lead DO
    PLAY({ d4 e c <c g })
  END;
  WAIT(1n)
END Hello.
```
#### Interpretation of Steve Reich's Phases piano piece

```text
module Phases
const ratio = 1.02; motif = {o5 e16 f# b >c# d <f# e >c# b <f# d >c#}
var piano1, piano2: voice

process Pattern
begin loop play(motif) end
end Pattern

begin tempo(140)
  piano1 := hire("Acoustic Grand Piano"); piano2 := hire("Acoustic Grand Piano")
  par
    with part = piano1 do Pattern end
  | with part = piano2, stretch = ratio, loud = -10 do Pattern end
  until round(length(motif) * ratio / (ratio - 1.0)) end // one full cycle
  wait(2n)
end Phases
```

### Precompiled versions

The following precompiled versions are available at this time:

- [Shannon CLI for Linux x86_64](http://software.rochus-keller.ch/shannon_linux_x64.tar.gz)
- [Shannon CLI for Windows x64](http://software.rochus-keller.ch/shannon_windows_x64.zip)

- [Shannon IDE for Linux x86_64](http://software.rochus-keller.ch/ShannonIDE_linux_x64.tar.gz)
- [Shannon IDE for Windows x64](http://software.rochus-keller.ch/ShannonIDE_windows_x64.zip)


Just download, unpack and run. Below is an instruction in case you want to build the tools yourself.

### How Kanon fits into the lineage

Algorithmic composition systems since Hiller and Isaacson's Illiac Suite split into two broad lines. One treats a piece as data: a list or score object that is generated, taken apart, transformed and iterated. OpenMusic, Opusmodus, the pattern objects of Common Music and SuperCollider, and the object graphs of Max belong to this line. Time appears at the end, when a player walks the structure and reads the next event. The other line treats a piece as a computation in time: Simula-style processes, Pla, FORMES and Common Music's `process`, the behaviours of Arctic and Nyquist, and the various live-coding languages. The notes are produced by code that runs while the clock advances.

Kanon belongs to the second line and adds to it what the process languages worked out for reactive systems.
The coordination constructs are those of Occam, Esterel and Céu:

- `PAR b1 | b2 END` is Occam's `PAR`: the branches run concurrently and the statement completes when all have terminated. A started process belongs to the extent of its parent, so a process ends only when its children have ended and there are no orphans. Common Music has no such rule: a sprouted process runs independently of the process that sprouted it, and waiting for its end has to be programmed by hand.
- `PAR ... UNTIL s END` is Esterel's `abort ... when S`, in the block form of Céu's `watching`: when the time has elapsed or the signal has been emitted, the remaining branches are killed at that instant and the runtime releases their sounding notes. Common Music has no construct that stops a running process on a cue.
- `SIGNAL`, `EMIT` and `AWAIT` are Esterel's broadcast signals: emission is instantaneous, every process waiting at that instant resumes at that instant, nothing is buffered and the emitter never blocks.
- `WAIT(d)` next to `AWAIT(s)` is Céu's pairing of time and events, which makes the passing of time an event like any other; Kanon does the same on logical time.
- The distinction between a procedure, which runs within one instant, and a process, which may consume time, is Esterel's rule that the host computation is instantaneous. The compiler enforces it: `WAIT` in a procedure is an error.
- The scheduler order is defined, not left to the implementation: processes ready at the same tick run first-in, first-out, branches of a `PAR` start in textual order, events emitted at the same tick are delivered in emission order.

The rest of the language is Oberon's: modules with explicit export, procedures, records and arrays, static types, and an LL(1) grammar with a few dozen keywords.

Most other composition environments, in contrast, start processes "fire-and-forget" and coordinate them through shared variables (Common Music's sprout), through combinators on behaviours (Nyquist's seq and sim), or through named cues and events (Sonic Pi's cue/sync, ChucK's Event), and use dynamic languages with little modularization support. 

### Why Kanon's approach is relevant

Kanon is designed to let a large composition be organized as a set of statically checked modules and independently evolving musical processes; modules make dependencies explicit and hide implementation details; processes and signals make the points of coordination explicit without forcing the entire score into a single control flow.

The compiler checks modules and their exports, procedure and process signatures, record and array access, the type of a signal's value, the process-context rule and the constancy of a phrase literal. For a piece that runs an hour, an error that would appear at minute forty in a dynamic language is found at compile time. Types also make tooling possible: an IDE knows every declaration and its uses, and a debugger shows typed values. 

In the iterated-object approach, the music has to be encoded in the data structure before anything plays, and interaction between parts is interaction between data. In the process approach, a texture is a set of processes; a section change is a signal; a drifting register is a process that changes a shared variable; a dynamic ramp is a process that runs alongside the others. Pieces with several time scales at once are easy to write this way.

The constructs from Occam and Esterel give this approach the safety it lacked in the other music systems: no orphan processes, no hanging notes after an abort, no race between parts that react to the same cue, and a defined order that makes the output a function of the program and its seed, in batch and in live mode. The same program generates the same notes when exported to a file, rendered to WAV or played live.

### Deterministic randomness

Chance is central to algorithmic music. But a piece must be reproducible. Shannon makes every random choice a function of the piece, its parameters and one integer seed value. The same seed gives the same notes on every platform and every output path.

This is realized in the runtime rather than by a global random state, as Common Music and Nyquist use:

- The seed of the piece yields the seed of the root process. Every process has its own generator, a Park-Miller minimal-standard generator, seeded from its parent's seed and the ordinal of the child among its parent's children. A process therefore draws the same numbers regardless of how many numbers other processes draw, and inserting or removing a process leaves the choices of all others unchanged.
- `RAND(n)` and everything built on it, the random functions and the distributions of `Pat`, draw from the generator of the current process.
- The performance noise of the environment (velocity, timing and length humanization) draws from three further generators per process, so switching humanization on or off changes how the notes are played but not which notes are chosen.
- The scheduler is deterministic: first-in first-out among processes ready at the same tick, textual order within a `PAR`, emission order among events of the same tick. No choice depends on wall-clock time or thread timing; live playback only maps the logical ticks to the audio clock.

The result is that a Kanon source describes a family of pieces indexed by the seed, each member of which is as exact as a score.

### LuaJIT inside 

The Kanon compiler translates each module directly to LuaJIT bytecode, with the same bytecode composer that the Luon and Oberon+ compilers use. The Shannon runtime loads the modules into an embedded LuaJIT VM.

- A module becomes a Lua chunk, a procedure a Lua function, a record or array a table, a procedure value or stream a closure, and a phrase literal a table built at compile time.
- A process is a Lua function run as a coroutine. `WAIT`, `AWAIT`, `PAR`, `START`, `EMIT` and `KILL` become calls into the runtime library (Shannon.lua) which also implements the scheduler.
- `WITH` pushes a table whose lookups fall through to the parent's environment, so bindings are inherited along the process tree at no cost beyond a table access.
- The libraries `Pat`, `Phr` and `GM` are written in Kanon itself.

The VM doesn't run the piece in real time. Instead, a sequencer (implemented in C++) asks the VM to generate all events up to a tick; the sequencer runs ahead of the audio or MIDI clock, or runs through the piece without a clock when rendering to a file. Every event crosses from Lua to C++ through one FFI function pointer, not through the Lua C API stack, and `HIRE` asks C++ to resolve a voice the same way.

### Integrated sound engine

Shannon comes with its own integrated synthesizer (instead of FluidSynth which I used for my earlier applications). I'm using TinySoundFont (tsf), a single-header SF2 player library, extended with Ogg Vorbis decoding for SF3 fonts; there is also an integrated Freeverb reverb; the generated audio is played via the integrated miniaudio library.

This architecture has the following advantages over e.g. FluidSynth:

- Rendering is a pure function of the event list, the fonts and the settings; a piece gives the same WAV on every run; between platforms, a few samples may differ by one bit because of floating-point rounding (observed between the Linux and Windows builds). FluidSynth is a real-time synthesizer with its own scheduler and thread; sample-exact placement of events from a tick-based sequencer is possible but not its normal mode.
- The engine knows the piece: a struck key damps its own previous sound as on a piano, the oldest voice is stolen when the polyphony is exhausted, the soft pedal reduces velocity, and each channel has a gain, pan and reverb send that the project addresses directly. With FluidSynth these would be approximations through MIDI controllers on a black box.
- The whole synthesizer, reverb and decoder are a few source files compiled into the application with no shared libraries, no daemon and no configuration; the same build runs on Linux, Windows and macOS (though only tested on Linux so far).

### IDE

The IDE has the same features as the command line tool, but direct access to all features via GUI functions.
The Kanon files have colored syntax and support semantic navigation and cross-referencing.

![IDE Screenshot](http://software.rochus-keller.ch/ShannonIDE_0.7_screenshot.png)

### Implementation status

- [x] Define and specify the composition language
- [x] Implement Kanon lexer, parser and AST
- [x] Implement runtime library and scheduler
- [x] Define and implement Shannon standard library (Pat, Phr, etc.) 
- [x] Implement the LJ backend for Kanon
- [x] Implement the sequencer and sound engine infrastructure
- [x] Implement commandline tool
- [x] Implement an IDE with source navigation (like Oberon+, Luon, etc.)
- [ ] Define and implement a "debugger" (with tracing, stepping, analysis, etc.)
- [ ] Write documentation for the tools (WIP)
- [ ] Write more tutorials and documented examples
- [ ] Implement MIDI input (via ports & files)

### How to build

Follow these steps if you want to build shannon yourself. The build is using LeanQt and the BUSY build system. Note that compiling on 
Linux requires the build essentials. On Mac and Windows there are no additional requirements than a toolchain.

1. Create a new directory; we call it the root directory here
1. Download https://github.com/rochus-keller/shannon/archive/refs/heads/master.zip and unpack it to the root directory; rename the resulting directory to "Shannon".
1. Download https://software.rochus-keller.ch/LuaJIT-2.1-patched.zip and unpack it to the root directory; rename the resulting directory to "LuaJIT-2.1" if necessary.
1. Download https://github.com/rochus-keller/LjTools/archive/refs/heads/master.zip and unpack it to the root directory; rename the resulting directory to "LjTools".
1. Download https://github.com/rochus-keller/LeanQt/archive/refs/heads/master.zip and unpack it to the root directory; rename the resulting directory to "LeanQt".
1. Download https://github.com/rochus-keller/BUSY/archive/refs/heads/master.zip and unpack it to the root directory; rename the resulting directory to "build".
1. Open a command line in the "LuaJIT-2.1" directory and follow the instructions there to build LuaJIT for your platform. 
1. Open a command line in the "build" directory and type `cc *.c -O2 -lm -o lua` or `cl /O2 /MD /Fe:lua.exe *.c` depending on whether you are on a Unix or Windows machine; wait a few seconds until the Lua executable is built.
1. Now type `./lua build.lua ../Shannon` (or `lua build.lua ../Shannon` on Windows); wait until the shannon executable is built; you find it in the output subdirectory.

Instead of the command line you can run the build using [LeanCreator](https://github.com/rochus-keller/LeanCreator) which uses multiple cores and thus builds faster.

Alternatively you can build Shannon.pro using Qt5 and qmake or QtCreator. You still need to build LuaJIT as indicated above.

If you want to build the IDE as well, you need also GuiTools: https://github.com/rochus-keller/GuiTools/archive/refs/heads/master.zip.
You can build it either with qmake or QtCreator using ShannonIde.pro; or you can use BUSY with `./lua build.lua ../Shannon -T all`.

### Support

If you need support or would like to post issues or feature requests please use the Github issue list at https://github.com/rochus-keller/shannon/issues or send an email to the author.

### License

Shannon is available under GPL 2 or 3. 


