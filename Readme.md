This is the continuation of the Kanon algorithmic composition language from MusicTools/Kanon.

The idea is to create an environment like Nyquist or Common Music, but for Kanon instead of Lisp/SAL.

I call it "Shannon" which is both complementary to Nyquist, but also indicates the pure symbolic approach of the language and environment.

Shannon will provide the synchronous concurrent environment for Kanon based on LuaJIT coroutines, with ideas from Simula, Esterel and Céu.

The standard library will include all interesting (symbolic algorithm) stuff from Common Music and Nyquist, so Taube's and Dannenberg's books can be used for reference.

I will no longer use FluidSynth, but implement my own SF2 player with tsf and miniaudio.
