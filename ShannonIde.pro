#/*
#* Copyright 2026 Rochus Keller <mailto:me@rochus-keller.ch>
#*
#* This file is part of the Shannon application.
#*
#* The following is the license that applies to this copy of the
#* application. For a license to use the application under conditions
#* other than those described here, please email to me@rochus-keller.ch.
#*
#* GNU General Public License Usage
#* This file may be used under the terms of the GNU General Public
#* License (GPL) versions 2.0 or 3.0 as published by the Free Software
#* Foundation and appearing in the file LICENSE.GPL included in
#* the packaging of this file. Please review the following information
#* to ensure GNU General Public Licensing requirements will be met:
#* http://www.fsf.org/licensing/licenses/info/GPLv2.html and
#* http://www.gnu.org/copyleft/gpl.html.
#*/

QT       += core gui widgets printsupport

TARGET = ShannonIde
TEMPLATE = app

INCLUDEPATH += . .. ../LuaJIT-2.1/src

DEFINES += _LJTOOLS_DONT_CREATE_TAIL_CALLS

SOURCES += \
    ShnIde.cpp \
    ShnProject.cpp \
    KanHighlighter.cpp \
    KanToken.cpp \
    KanTokenType.cpp \
    KanLexer.cpp \
    KanAst.cpp \
    KanParser2.cpp \
    KanValidator2.cpp \
    KanPhraseTokenType.cpp \
    KanLjbcGen.cpp \
    ShnEventQueue.cpp \
    ShnReverb.cpp \
    ShnSynth.cpp \
    ShnVorbis.c \
    ShnRenderer.cpp \
    ShnAudioOut.cpp \
    ShnMiniaudio.c \
    ShnMidiOut.cpp \
    ShnSound.cpp \
    ShnSettingsDialog.cpp \
    ShnSmfWriter.cpp \
    ShnWavWriter.cpp \
    ShnSequencer.cpp \
    ShnMixer.cpp \
    thirdparty/RtMidi.cpp \
    ../LjTools/Engine3.cpp \
    ../LjTools/LuaJitHelper.cpp \
    ../LjTools/LuaJitComposer2.cpp \
    ../LjTools/LuaJitBytecode2.cpp \
    ../GuiTools/CodeEditor.cpp \
    ../GuiTools/DocTabWidget.cpp \
    ../GuiTools/DocSelector.cpp

HEADERS += \
    ShnIde.h \
    ShnProject.h \
    KanHighlighter.h \
    KanRowCol.h \
    KanToken.h \
    KanTokenType.h \
    KanLexer.h \
    KanAst.h \
    KanParser2.h \
    KanValidator2.h \
    KanPhraseTokenType.h \
    KanLjbcGen.h \
    ShnEvent.h \
    ShnEventQueue.h \
    ShnReverb.h \
    ShnSynth.h \
    ShnRenderer.h \
    ShnAudioOut.h \
    ShnMidiOut.h \
    ShnSound.h \
    ShnSettingsDialog.h \
    ShnSmfWriter.h \
    ShnWavWriter.h \
    ShnSequencer.h \
    ShnMixer.h \
    ../LjTools/Engine3.h \
    ../LjTools/LuaJitHelper.h \
    ../LjTools/LuaJitComposer2.h \
    ../LjTools/LuaJitBytecode2.h \
    ../GuiTools/CodeEditor.h \
    ../GuiTools/DocTabWidget.h \
    ../GuiTools/DocSelector.h \
    Version.h

include( ../GuiTools/Menu.pri )

RESOURCES += Shannon.qrc \
    Ide.qrc

win32 {
    DEFINES += __WINDOWS_MM__
    LIBS += -L../LuaJIT-2.1/src -llua51 -lwinmm -lole32
}
linux {
    DEFINES += __LINUX_ALSA__
    LIBS += $$absolute_path(../LuaJIT-2.1/src/libluajit.a, $$_PRO_FILE_PWD_)
    LIBS += -lasound -lpthread -ldl -lm
    QMAKE_LFLAGS += -rdynamic
}
macx {
    DEFINES += __MACOSX_CORE__
    LIBS += $$absolute_path(../LuaJIT-2.1/src/libluajit.a, $$_PRO_FILE_PWD_)
    LIBS += -framework CoreMIDI -framework CoreAudio -framework CoreFoundation -framework AudioToolbox
    QMAKE_LFLAGS += -rdynamic
}

CONFIG(debug, debug|release) {
        DEFINES += _DEBUG
}

!win32 {
    QMAKE_CXXFLAGS += -Wno-reorder -Wno-unused-parameter -Wno-unused-function -Wno-unused-variable
}
