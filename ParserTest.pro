QT       += core

QT       -= gui

TARGET = ParserTest
CONFIG   += console
CONFIG   -= app_bundle

TEMPLATE = app

INCLUDEPATH += ..

DEFINES += _DEBUG
 

QMAKE_CXXFLAGS += -Wno-reorder -Wno-unused-parameter -Wno-unused-function -Wno-unused-variable

INCLUDEPATH += .. ../LuaJIT/src

DEFINES += _LJTOOLS_DONT_CREATE_TAIL_CALLS


HEADERS += \
    ShnSequencer.h \
    ShnEvent.h \
    ../LjTools/LuaJitBytecode.h \
    ../LjTools/Engine2.h \
    ../LjTools/LuaJitComposer.h \
    ../LjTools/LuaJitHelper.h \
    KanAst.h \
    KanLexer.h \
    KanLjbcGen.h \
    KanParser2.h \
    KanPhraseParser.h \
    KanPhraseTokenType.h \
    KanRowCol.h \
    KanToken.h \
    KanTokenType.h \
    KanValidator2.h

SOURCES += \
    ShnSequencer.cpp \
    ../LjTools/LuaJitBytecode.cpp \
    ../LjTools/Engine2.cpp \
    ../LjTools/LuaJitComposer.cpp \
    ../LjTools/LuaJitHelper.cpp \
    KanAst.cpp \
    KanLexer.cpp \
    KanLjbcGen.cpp \
    KanParser2.cpp \
    KanPhraseParser.cpp \
    KanPhraseTokenType.cpp \
    KanToken.cpp \
    KanTokenType.cpp \
    KanValidator2.cpp \
    ParserTest.cpp

win32 {
    LIBS += -L../LuaJIT/src -llua51
}
linux {
    include( ../LuaJIT/src/LuaJit.pri ){
        LIBS += -ldl
    } else {
        LIBS += -lluajit
    }
    QMAKE_LFLAGS += -rdynamic -ldl
    #rdynamic is required so that the LjLibFfi functions are visible to LuaJIT FFI
}
macx {
    include( ../LuaJIT/src/LuaJit.pri )
    QMAKE_LFLAGS += -rdynamic -ldl -pagezero_size 10000 -image_base 100000000
}
