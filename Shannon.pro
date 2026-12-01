QT  += core
QT  -= Gui Widgets

TARGET = shannon
TEMPLATE = app

INCLUDEPATH += .. ../LuaJIT-2.1/src

DEFINES += _LJTOOLS_DONT_CREATE_TAIL_CALLS

SOURCES += \
    ShnMain.cpp \
    ShnEventQueue.cpp \
    ShnReverb.cpp \
    ShnSynth.cpp \
    ShnVorbis.c \
    ShnRenderer.cpp \
    ShnAudioOut.cpp \
    ShnMiniaudio.c \
    ShnMidiOut.cpp \
    ShnSound.cpp \
    ShnSmfWriter.cpp \
    ShnWavWriter.cpp \
    ShnSequencer.cpp \
    ShnProject.cpp \
    KanToken.cpp \
    KanTokenType.cpp \
    KanLexer.cpp \
    KanAst.cpp \
    KanParser2.cpp \
    KanValidator2.cpp \
    KanPhraseTokenType.cpp \
    KanLjbcGen.cpp \
    thirdparty/RtMidi.cpp \
    ../LjTools/Engine3.cpp \
    ../LjTools/LuaJitHelper.cpp \
    ../LjTools/LuaJitComposer2.cpp \
    ../LjTools/LuaJitBytecode2.cpp

HEADERS += \
    ShnEvent.h \
    ShnEventQueue.h \
    ShnReverb.h \
    ShnSynth.h \
    ShnRenderer.h \
    ShnAudioOut.h \
    ShnMidiOut.h \
    ShnSound.h \
    ShnSmfWriter.h \
    ShnWavWriter.h \
    ShnSequencer.h \
    ShnProject.h \
    ShnReader.h \
    KanRowCol.h \
    KanValidator2.h \
    KanLjbcGen.h \
    KanAst.h \
    KanLexer.h \
    KanParser2.h \
    KanTokenType.h \
    KanPhraseTokenType.h \
    KanToken.h \
    ../LjTools/Engine3.h \
    ../LjTools/LuaJitHelper.h \
    Version.h

RESOURCES += Shannon.qrc

win32 {
    DEFINES += __WINDOWS_MM__
    LIBS += -L../LuaJIT-2.1/src -llua51 -lwinmm -lole32
}
linux {
    DEFINES += __LINUX_ALSA__
    LIBS += ../LuaJIT-2.1/src/libluajit.a
    LIBS += -lasound -lpthread -ldl -lm
    QMAKE_LFLAGS += -rdynamic
}
macx {
    DEFINES += __MACOSX_CORE__
    LIBS += ../LuaJIT-2.1/src/libluajit.a
    LIBS += -framework CoreMIDI -framework CoreAudio -framework CoreFoundation -framework AudioToolbox
    QMAKE_LFLAGS += -rdynamic
}

CONFIG(debug, debug|release) {
        DEFINES += _DEBUG
}

!win32 {
    QMAKE_CXXFLAGS += -Wno-reorder -Wno-unused-parameter -Wno-unused-function -Wno-unused-variable
}
