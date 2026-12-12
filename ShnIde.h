#ifndef SHNIDE_H
#define SHNIDE_H

/*
* Copyright 2026 Rochus Keller <mailto:me@rochus-keller.ch>
*
* This file is part of the Shannon algorithmic composition environment.
*
* The following is the license that applies to this copy of the
* application. For a license to use the application under conditions
* other than those described here, please email to me@rochus-keller.ch.
*
* GNU General Public License Usage
* This file may be used under the terms of the GNU General Public
* License (GPL) versions 2.0 or 3.0 as published by the Free Software
* Foundation and appearing in the file LICENSE.GPL included in
* the packaging of this file. Please review the following information
* to ensure GNU General Public Licensing requirements will be met:
* http://www.fsf.org/licensing/licenses/info/GPLv2.html and
* http://www.gnu.org/copyleft/gpl.html.
*/

// Adopted from LnIde

#include <QMainWindow>
#include <QElapsedTimer>
#include "ShnSound.h"

class QTreeWidget;
class QTreeWidgetItem;
class QPlainTextEdit;
class QTimer;
class QLabel;
class QAction;
class QSlider;

namespace Lua
{
    class Engine3;
}

namespace Gui
{
    class AutoMenu;
}

namespace Kan {
    class Declaration;
    class Symbol;
}

namespace Shn
{
    using Kan::Declaration;
    using Kan::Symbol;
    class Project;
    class Sequencer;
    class Synth;
    class SynthSet;
    class EventQueue;
    class Renderer;
    class AudioOut;
    class MidiOut;
    class MidiIn;
    class Mixer;
    class Player;
    class Clock;
    class SmfWriter;
    class ShnProcessView;

    class Ide : public QMainWindow
    {
        Q_OBJECT
    public:
        Q_INVOKABLE int askRate();
        static int rateHandler(void*);

        Ide(QWidget *parent = 0);
        ~Ide();

        void loadFile( const QString& path );
        void logMessage(const QString& , bool err = false);
        void setNullAudio(bool on) { d_nullAudio = on; }

    protected:
        virtual bool eventFilter(QObject* watched, QEvent* event);
        class Editor;
        class DocTab;
        class Debugger;
        struct Location
        {
            quint32 d_line;
            quint16 d_col;
            quint16 d_yoff;
            QString d_file;
            bool operator==( const Location& rhs ) { return d_line == rhs.d_line && d_col == rhs.d_col &&
                        d_file == rhs.d_file; }
            Location(const QString& f, quint32 l, quint16 c, quint16 y ):d_line(l),d_col(c),d_yoff(y),d_file(f){}
        };
        enum Mode { Idle, Playing, Debugging };

        void createTerminal();
        void createMods();
        void createMod();
        void createErrs();
        void createXref();
        void fillXref();
        void syncEditorMarks(Declaration* selected, Declaration* module);
        void gotoDecl(Declaration*);
        void createStack();
        void createLocals();
        void createMixer();
        void syncSound();
        void syncMaster();
        void applyMasterGain();
        void createMenu();
        void createMenuBar();
        void closeEvent(QCloseEvent* event);
        bool checkSaved( const QString& title );
        bool prepareWavExport(QByteArray& piece, double& maxMs);
        bool askWavDuration(double& maxMs);
        bool compile(bool doGenerate = false);
        bool generate();
        bool start(bool debug, bool recompile = true);
        bool exportMidi(const QByteArray& piece, const QString& path);
        bool exportWav(const QByteArray& piece, const QString& path, double maxMs, double gainDb);
        bool analyzeLevel(const QByteArray& piece, double maxMs, double gainDb,
                          float& peak, qint64& peakFrame, double& sumSquares, qint64& frames);
        QByteArray currentPiece(bool ask);
        void stop();
        void measure(const QByteArray& piece);
        void setPaused(bool);
        void updateTimeBar();
        QString timeBarToolTip(int value) const;
        void createTransport();
        void fillMods();
        void fillModule(Declaration* m);
        void addTopCommands(Gui::AutoMenu * pop);
        Editor* showEditor(const QString& path, int row = -1, int col = -1, bool setMarker = false , bool center = false);
        void showEditor( const Location& );
        void createMenu( Editor* );
        void addDebugMenu(Gui::AutoMenu * pop);
        void addPlayMenu(Gui::AutoMenu * pop);
        bool luaRuntimeMessage(const QString&, const QString& file);
        void fillStack();
        void fillLocals();
        void removePosMarkers();
        void enableDbgMenu();
        void pushLocation( const Location& );
        Lua::Engine3* lua() const;

    protected slots:
        void onCompile();
        void onGenerate();
        void onPlay();
        void onDebug();
        void onStop();
        void onPause();
        void onSeek();
        void onTimeBarMoved(int);
        void onTick();
        void onNewPro();
        void onOpenPro();
        void onSavePro();
        void onSaveFile();
        void onSaveAs();
        void onCaption();
        void onFullScreen();
        void onModsDblClicked(QTreeWidgetItem*,int);
        void onModDblClicked(QTreeWidgetItem*,int);
        void onStackDblClicked(QTreeWidgetItem*,int);
        void onTabChanged();
        void onTabClosing(int);
        void onEditorChanged();
        void onErrorsDblClicked();
        void onCursor();
        void onXrefDblClicked();
        void onErrors();
        void onOpenFile();
        void onAddFiles();
        void onNewModule();
        void onRemoveFile();
        void onSetMain();
        void onSetSeed();
        void onSetParams();
        void onSounds();
        void onSetMidiPort();
        void onLogMessage(const QString&, bool);
        void onSettings();
        void onMasterSlider(int);
        void onMixerMaster(float);
        void onMixerChanged();
        void onMute(bool);
        void onExportMidi();
        void onExportWav();
        void onAnalyzeLevel();
        void onProcessNavigate(const QString&, int, bool);
        void onBreak();
        void handleGoBack();
        void handleGoForward();
        void onUpdateLocation(int line, int col );
        void onToggleBreakPt();
        void onSingleStep();
        void onStepOver();
        void onStepOut();
        void onContinue();
        void onLuaNotify( int messageType, QByteArray val1, int val2 );
        void onAbout();

    private:
        Project* d_pro;
        DocTab* d_tab;
        Debugger* d_dbg;

        QPlainTextEdit* d_term;
        QTreeWidget* d_mods;
        QTreeWidget* d_mod;
        QHash<Declaration*,QTreeWidgetItem*> d_modIdx;
        QTreeWidget* d_stack;
        QTreeWidget* d_locals;
        QTreeWidget* d_errs;
        QTreeWidget* d_xref;
        QLabel* d_xrefTitle;
        QLabel* d_modTitle;
        QList<Location> d_backHisto;
        QList<Location> d_forwardHisto;
        QAction* d_dbgBreak;
        QAction* d_dbgAbort;
        QAction* d_dbgContinue;
        QAction* d_dbgStepIn;
        QAction* d_dbgStepOver;
        QAction* d_dbgStepOut;

        QHash<QString,QSet<quint32> > d_breaks; // file path -> line numbers
        Sequencer* d_seq;
        SynthSet* d_synth;
        EventQueue* d_audioQ;
        EventQueue* d_midiQ;
        Renderer* d_renderer;
        AudioOut* d_audio;
        int d_lateBlocks;
        QElapsedTimer d_lateLog;
        MidiOut* d_midi;
        Mixer* d_mixer;
        QSlider* d_masterSlider;
        QAction* d_muteAction;
        bool d_isMuted;
        QByteArray d_lastPiece;
        Clock* d_clock;
        Player* d_player;
        QTimer* d_timer;
        SoundIndex d_soundIndex;
        Mode d_mode;

        bool d_nullAudio;
        bool d_inAdvance;
        bool d_stopPending;
        bool d_pushBackLock;

        QSlider* d_timeBar;
        QLabel* d_timeLabel;
        ShnProcessView* d_processView;
        QAction* d_pauseAct;
        QByteArray d_extentKey; // of the measured piece
        QByteArray d_extentPiece;
        Declaration* d_curModule;

        double d_extentMs, d_startMs;
        bool d_bounded, d_interactive, d_paused, d_seeking, d_lock2;
    };
}

#endif // SHNIDE_H
