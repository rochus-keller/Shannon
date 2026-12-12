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

#include "ShnIde.h"
#include "KanHighlighter.h"
#include "ShnProject.h"
#include "KanLjbcGen.h"
#include "KanAst.h"
#include "ShnSequencer.h"
#include "ShnSynth.h"
#include "ShnEventQueue.h"
#include "ShnRenderer.h"
#include "ShnAudioOut.h"
#include "ShnMidiOut.h"
#include "ShnMixer.h"
#include "ShnSettingsDialog.h"
#include "ShnSmfWriter.h"
#include "ShnWavWriter.h"
#include "Version.h"
#include <LjTools/Engine3.h>
#include <GuiTools/AutoMenu.h>
#include <GuiTools/CodeEditor.h>
#include <GuiTools/AutoShortcut.h>
#include <GuiTools/DocTabWidget.h>
#include <QtDebug>
#include <QDockWidget>
#include <QApplication>
#include <math.h>
#include <QDir>
#include <QSettings>
#include <QShortcut>
#include <QScrollBar>
#include <QMessageBox>
#include <QFileDialog>
#include <QFile>
#include <QFileInfo>
#include <QHeaderView>
#include <QTreeWidget>
#include <QLabel>
#include <QMenu>
#include <QVBoxLayout>
#include <QPlainTextEdit>
#include <QInputDialog>
#include <QCheckBox>
#include <QDialog>
#include <QSpinBox>
#include <QDoubleSpinBox>
#include <QPushButton>
#include <QLineEdit>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QSlider>
#include <QProxyStyle>
#include <QCryptographicHash>
#include <QToolBar>
#include <QScrollArea>
#include <QThread>
#include <QTimer>
#include <QCloseEvent>
#include <QCursor>
#include <QDesktopWidget>
#include <QDateTime>
#include <QHelpEvent>
#include <QMouseEvent>
#include <QProgressDialog>
#include <QElapsedTimer>
#include <QStyleOptionSlider>
#include <QToolTip>
#include <algorithm>
#include <lua.hpp>
using namespace Shn;
using namespace Kan;

#ifdef Q_OS_MAC
#define SHN_BREAK_SC "SHIFT+F8"
#define SHN_ABORT_SC "CTRL+SHIFT+Y"
#define SHN_CONTINUE_SC "CTRL+Y"
#define SHN_STEPIN_SC "CTRL+SHIFT+I"
#define SHN_STEPOVER_SC "CTRL+SHIFT+O"
#define SHN_STEPOUT_SC "SHIFT+F11"
#define SHN_TOGBP_SC "F8"
#define SHN_GOBACK_SC "ALT+CTRL+Left"
#define SHN_GOFWD_SC "ALT+CTRL+Right"
#define SHN_NEXTDOC_SC "ALT+TAB"
#define SHN_PREVDOC_SC "ALT+SHIFT+TAB"
#else
#define SHN_BREAK_SC "SHIFT+F9"
#define SHN_ABORT_SC "SHIFT+F5"
#define SHN_CONTINUE_SC "F5"
#define SHN_STEPIN_SC "F11"
#define SHN_STEPOVER_SC "F10"
#define SHN_STEPOUT_SC "SHIFT+F11"
#define SHN_TOGBP_SC "F9"
#define SHN_GOBACK_SC "ALT+Left"
#define SHN_GOFWD_SC "ALT+Right"
#define SHN_NEXTDOC_SC "CTRL+TAB"
#define SHN_PREVDOC_SC "CTRL+SHIFT+TAB"
#endif

static const int s_rate = 44100;

struct WavRenderResult
{
    qint64 frames;
    float peak;
    qint64 peakFrame;
    double sumSquares;
    bool cancelled;
    QString error;
    QString warning;
    WavRenderResult():frames(0),peak(0),peakFrame(0),sumSquares(0),cancelled(false) {}
};

static bool reportWavProgress(void* data, qint64 frames, qint64 total)
{
    QProgressDialog* progress = static_cast<QProgressDialog*>(data);
    const qint64 limit = total > 0 ? total : frames;
    progress->setValue(int(1000 * qMin(frames, limit) / limit));
    QApplication::processEvents(QEventLoop::AllEvents, 20);
    return !progress->wasCanceled();
}

static bool renderOfflineWav(const QString& piece, const QStringList& fontPaths,
                             const SoundSettings& settings, quint32 seed,
                             const QMap<QByteArray,QByteArray>& params, bool bounded,
                             double extentMs, double maxMs, float masterGain, WavWriter* writer,
                             QProgressDialog* progress, qint64 progressFrames,
                             WavRenderResult& result)
{
    result = WavRenderResult();
    SynthSet synths;
    QStringList warnings;
    if( !synths.load(fontPaths, s_rate, &warnings) )
    {
        result.error = QString("cannot load embedded default soundfont");
        return false;
    }
    SoundIndex index;
    if( !index.load(fontPaths, &warnings) )
    {
        result.error = QString("cannot load embedded default soundfont");
        return false;
    }
    if( !warnings.isEmpty() )
        result.warning = warnings.join("\n");
    settings.applyReverbTo(&synths);
    synths.setMasterGain(masterGain);

    Sequencer seq;
    seq.setSoundSettings(&index, &settings);
    seq.setSynthActive(true);
    if( !seq.init(seed, params) )
    {
        result.error = seq.lastError();
        return false;
    }
    if( seq.getEngine() )
    {
        seq.getEngine()->setPrintToStdout(false);
        seq.getEngine()->setJit(false);
        seq.getEngine()->setInterruptible(true);
    }
    if( !seq.begin(piece) )
    {
        result.error = seq.lastError();
        return false;
    }
    EventQueue queue;
    seq.addSink(&queue);
    const qint64 limitFrames = qMax(qint64(1), qint64((bounded ? extentMs : maxMs) * s_rate / 1000.0));
    OfflineRenderResult rendered;
    const bool ok = Shn::renderOfflineWav(&seq, &synths, settings, &queue, 0, s_rate,
                                           bounded, limitFrames, progressFrames, bounded,
                                           writer, reportWavProgress, progress, rendered);
    result.frames = rendered.frames;
    result.peak = rendered.peak;
    result.peakFrame = rendered.peakFrame;
    result.sumSquares = rendered.sumSquares;
    result.cancelled = rendered.cancelled;
    result.error = rendered.error;
    return ok;
}

class RendererClock : public Clock
{
public:
    RendererClock(Renderer* r):d_r(r) {}
    quint32 currentTick() const { return d_r->currentTick(); }
private:
    Renderer* d_r;
};

class MidiClock : public Clock
{
public:
    MidiClock(MidiOut* m):d_m(m) {}
    quint32 currentTick() const { return d_m->currentTick(); }
private:
    MidiOut* d_m;
};

class Ide::Editor : public CodeEditor
{
public:
    Editor(Ide* p, Project* pro):CodeEditor(p),d_ide(p),d_pro(pro)
    {
        setCharPerTab(2);
        setTypingLatency(400);
        setPaintIndents(false);
        d_hl = new Highlighter( document() );
        for( int i = 0; i < Builtin::Max; i++ )
            d_hl->addBuiltIn(Builtin::name[i]);
        for( int i = BasicType::BOOLEAN; i < BasicType::Max; i++ )
            d_hl->addBuiltIn(BasicType::name[i]);
        d_hl->addBuiltIn("TONE");
        d_hl->addBuiltIn("VOICE");
        for( int i = 0; i < EnvVar::Max; i++ )
            d_hl->addBuiltIn(EnvVar::name[i]);
        updateTabWidth();
        QSettings set;
        if( !set.contains("CodeEditor/Font") )
        {
            QFont monospace("Monospace",9);
            if( !monospace.exactMatch() )
            {
                monospace = QFont("DejaVu Sans Mono",9);
                monospace.setStyleName("Book");
            }
            setFont(monospace);
        }
    }

    Ide* d_ide;
    Highlighter* d_hl;
    Project* d_pro;

    void clearBackHisto()
    {
        d_backHisto.clear();
    }

    ESL d_nonTerms, d_link;

    void markNonTerms(const SymList& syms)
    {
        d_nonTerms.clear();
        QTextCharFormat format;
        format.setBackground( QColor(237,235,243) );
        foreach( Symbol* s, syms )
        {
            QTextCursor c( document()->findBlockByNumber( qMax(int(s->pos.d_row - 1),0)) );
            c.setPosition( c.position() + qMax(int(s->pos.d_col - 1), 0) );
            c.setPosition( c.position() + s->len, QTextCursor::KeepAnchor );
            QTextEdit::ExtraSelection sel;
            sel.format = format;
            sel.cursor = c;
            d_nonTerms << sel;
        }
        updateExtraSelections();
    }

    Symbol* symbolAt(const QPoint& p)
    {
        QTextCursor cur = cursorForPosition(p);
        return d_pro->findSymbolBySourcePos(getPath(), cur.blockNumber() + 1, cur.positionInBlock() + 1);
    }

    void mousePressEvent(QMouseEvent* e)
    {
        if( !d_link.isEmpty() )
        {
            QApplication::restoreOverrideCursor();
            d_link.clear();
        }
        if( QApplication::keyboardModifiers() == Qt::ControlModifier )
        {
            Symbol* s = symbolAt(e->pos());
            if( s )
            {
                QTextCursor cur = cursorForPosition(e->pos());
                d_ide->pushLocation( Ide::Location( getPath(), cur.blockNumber(), cur.positionInBlock(),
                                                    verticalScrollBar()->value() ) );
                d_ide->gotoDecl(s->decl);
            }
            updateExtraSelections();
        }else
            CodeEditor::mousePressEvent(e);
    }

    void mouseMoveEvent(QMouseEvent* e)
    {
        CodeEditor::mouseMoveEvent(e);
        if( QApplication::keyboardModifiers() == Qt::ControlModifier )
        {
            Symbol* s = symbolAt(e->pos());
            const bool alreadyArrow = !d_link.isEmpty();
            d_link.clear();
            if( s )
            {
                QTextCursor c( document()->findBlockByNumber( qMax(int(s->pos.d_row - 1),0)) );
                c.setPosition( c.position() + qMax(int(s->pos.d_col - 1), 0) );
                c.setPosition( c.position() + s->len, QTextCursor::KeepAnchor );
                QTextEdit::ExtraSelection sel;
                sel.cursor = c;
                sel.format.setFontUnderline(true);
                d_link << sel;
                if( !alreadyArrow )
                    QApplication::setOverrideCursor(Qt::ArrowCursor);
            }
            if( alreadyArrow && d_link.isEmpty() )
                QApplication::restoreOverrideCursor();
            updateExtraSelections();
        }else if( !d_link.isEmpty() )
        {
            QApplication::restoreOverrideCursor();
            d_link.clear();
            updateExtraSelections();
        }
    }

    void updateExtraSelections()
    {
        ESL sum;

        QTextEdit::ExtraSelection line;
        line.format.setBackground(QColor(Qt::yellow).lighter(170));
        line.format.setProperty(QTextFormat::FullWidthSelection, true);
        line.cursor = textCursor();
        line.cursor.clearSelection();
        sum << line;

        sum << d_nonTerms;

        QTextCharFormat errorFormat;
        errorFormat.setUnderlineStyle(QTextCharFormat::WaveUnderline);
        errorFormat.setUnderlineColor(Qt::magenta);
        for( int i = 0; i < d_pro->getErrors().size(); i++ )
        {
            const Project::Error& e = d_pro->getErrors().at(i);
            if( e.path != getPath() || e.pos.d_row == 0 )
                continue;
            QTextCursor c( document()->findBlockByNumber(e.pos.d_row - 1) );
            c.setPosition( c.position() + qMax(int(e.pos.d_col) - 1, 0) );
            c.movePosition(QTextCursor::EndOfWord, QTextCursor::KeepAnchor);

            QTextEdit::ExtraSelection sel;
            sel.format = errorFormat;
            sel.cursor = c;
            sel.format.setToolTip(e.msg);
            sum << sel;
        }
        sum << d_link;
        setExtraSelections(sum);
    }
};

class Ide::DocTab : public DocTabWidget
{
public:
    DocTab(QWidget* p):DocTabWidget(p,false) {}

    bool isUnsaved(int i)
    {
        Ide::Editor* edit = static_cast<Ide::Editor*>( widget(i) );
        return edit->isModified();
    }

    bool save(int i)
    {
        Ide::Editor* edit = static_cast<Ide::Editor*>( widget(i) );
        return edit->saveToFile( edit->getPath(), false );
    }
};

class Ide::Debugger : public Lua::DbgShell3
{
public:
    Ide* d_ide;
    Debugger(Ide* ide):d_ide(ide){}
    void handleBreak( Lua::Engine3* lua, const QByteArray& source, quint32 line )
    {
        // the logical clock stops with the renderer; queued notes are held by the synth
        if( d_ide->d_renderer )
            d_ide->d_renderer->setPaused(true);
        if( d_ide->d_synth )
            d_ide->d_synth->allSoundOff();

        QByteArray msg = lua->getValueString(1).simplified();
        d_ide->enableDbgMenu();
        d_ide->fillStack();
        d_ide->fillLocals();

        if( msg.startsWith('"') )
            msg = msg.mid(1,msg.size()-2);
        if( !lua->isBreakHit() )
        {
            if( d_ide->luaRuntimeMessage(QString::fromUtf8(msg),QString::fromUtf8(source)) )
                d_ide->onErrors();
        }

        while( lua->isWaiting() )
        {
            QApplication::processEvents(QEventLoop::AllEvents | QEventLoop::WaitForMoreEvents );
            QApplication::flush();
        }
        d_ide->removePosMarkers();
        d_ide->enableDbgMenu();
        d_ide->d_stack->clear();
        d_ide->d_locals->clear();
        if( d_ide->d_renderer )
            d_ide->d_renderer->setPaused(d_ide->d_paused);
    }
    void handleAliveSignal(Lua::Engine3*)
    {
        QApplication::processEvents(QEventLoop::AllEvents);
        QApplication::flush();
    }
};

class TimeBarStyle : public QProxyStyle
{
public:
    // a click moves the handle to the position instead of paging
    int styleHint(StyleHint hint, const QStyleOption* option, const QWidget* widget, QStyleHintReturn* ret) const
    {
        if( hint == QStyle::SH_Slider_AbsoluteSetButtons )
            return Qt::LeftButton;
        return QProxyStyle::styleHint(hint, option, widget, ret);
    }
};

class MeasureShell : public Lua::DbgShell3
{
public:
    QElapsedTimer d_timer;
    int d_limit;
    MeasureShell(int limit):d_limit(limit) { d_timer.start(); }
    void handleBreak( Lua::Engine3*, const QByteArray&, quint32 ) {}
    void handleAliveSignal( Lua::Engine3* e )
    {
        if( d_timer.elapsed() > d_limit )
            e->terminate(true);
    }
};

static QString formatTime(double ms)
{
    const qint64 s = qint64(ms / 1000.0);
    if( s >= 3600 )
        return QString("%1:%2:%3").arg(s / 3600).arg(s / 60 % 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0'));
    return QString("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QChar('0'));
}

static const double s_maxMs = 10 * 3600 * 1000.0; // assumed length of a piece which does not end

static Ide* s_this = 0;
static QtMessageHandler s_oldHandler = 0;
static void messageHander(QtMsgType type, const QMessageLogContext& ctx, const QString& message)
{
    if( s_oldHandler )
        s_oldHandler(type, ctx, message );
    if( s_this == 0 )
        return;
    QString text;
    bool error = false;
    switch(type)
    {
    case QtWarningMsg:
        text = QLatin1String("WRN: ") + message;
        break;
    case QtCriticalMsg:
    case QtFatalMsg:
        text = QLatin1String("ERR: ") + message;
        error = true;
        break;
    default:
        break;
    }
    if( text.isEmpty() )
        return;
    if( QThread::currentThread() == s_this->thread() )
        s_this->logMessage(text, error);
    else
        QMetaObject::invokeMethod(s_this, "onLogMessage", Qt::QueuedConnection,
                                  Q_ARG(QString, text), Q_ARG(bool, error));
}

static QAction* dbgAction(QWidget* w, const QString& name, const char* sc, const char* slot)
{
    QAction* a = new QAction(name,w);
    a->setShortcutContext(Qt::ApplicationShortcut);
    a->setShortcut(QKeySequence(sc));
    w->addAction(a);
    QObject::connect( a, SIGNAL(triggered(bool)),w,slot );
    return a;
}

static double parseTraceTime(const QString& value)
{
    const QStringList parts = value.split(':');
    if( parts.isEmpty() || parts.size() > 3 )
        return -1;
    double seconds = 0;
    for( int i = 0; i < parts.size(); i++ )
    {
        bool ok = false;
        const double v = parts[i].toDouble(&ok);
        if( !ok || v < 0 )
            return -1;
        seconds = seconds * 60.0 + v;
    }
    return seconds * 1000.0;
}

Ide::Ide(QWidget *parent)
    : QMainWindow(parent),d_seq(0),d_audioQ(0),d_midiQ(0),d_renderer(0),d_audio(0),d_lateBlocks(0),d_midi(0),d_mixer(0),d_masterSlider(0),d_muteAction(0),d_isMuted(false),
      d_clock(0),d_player(0),d_mode(Idle),d_nullAudio(false),d_inAdvance(false),d_stopPending(false),
      d_pushBackLock(false),d_timeBar(0),d_timeLabel(0),d_processView(0),d_pauseAct(0),d_extentMs(0),d_startMs(0),
      d_bounded(false),d_interactive(false),d_paused(false),d_seeking(false),d_curModule(0),d_lock2(false)
{
    s_this = this;

    d_pro = new Project(this);
    d_dbg = new Debugger(this);
    d_synth = new SynthSet();
    d_seq = new Sequencer();
    d_timer = new QTimer(this);
    d_timer->setInterval(10);
    connect( d_timer, SIGNAL(timeout()), this, SLOT(onTick()) );

    d_tab = new DocTab(this);
    d_tab->setCloserIcon(":/images/close.png");
    Gui::AutoMenu* pop = new Gui::AutoMenu( d_tab, true );
    pop->addCommand( tr("Forward Tab"), d_tab, SLOT(onDocSelect()), tr(SHN_NEXTDOC_SC) );
    pop->addCommand( tr("Backward Tab"), d_tab, SLOT(onDocSelect()), tr(SHN_PREVDOC_SC) );
    pop->addCommand( tr("Close Tab"), d_tab, SLOT(onCloseDoc()), tr("CTRL+W") );
    pop->addCommand( tr("Close All"), d_tab, SLOT(onCloseAll()) );
    pop->addCommand( tr("Close All Others"), d_tab, SLOT(onCloseAllButThis()) );
    addTopCommands( pop );

    new Gui::AutoShortcut( tr(SHN_NEXTDOC_SC), this, d_tab, SLOT(onDocSelect()) );
    new Gui::AutoShortcut( tr(SHN_PREVDOC_SC), this, d_tab, SLOT(onDocSelect()) );
    new Gui::AutoShortcut( tr("CTRL+W"), this, d_tab, SLOT(onCloseDoc()) );

    connect( d_tab, SIGNAL( currentChanged(int) ), this, SLOT(onTabChanged() ) );
    connect( d_tab, SIGNAL(closing(int)), this, SLOT(onTabClosing(int)) );

    setDockNestingEnabled(true);
    setCorner( Qt::BottomRightCorner, Qt::RightDockWidgetArea );
    setCorner( Qt::BottomLeftCorner, Qt::LeftDockWidgetArea );
    setCorner( Qt::TopRightCorner, Qt::RightDockWidgetArea );
    setCorner( Qt::TopLeftCorner, Qt::LeftDockWidgetArea );

    d_dbgBreak = dbgAction(this, tr("Break"), SHN_BREAK_SC, SLOT(onBreak()));
    d_dbgAbort = dbgAction(this, tr("Stop"), SHN_ABORT_SC, SLOT(onStop()));
    d_dbgContinue = dbgAction(this, tr("Continue"), SHN_CONTINUE_SC, SLOT(onContinue()));
    d_dbgStepIn = dbgAction(this, tr("Step In"), SHN_STEPIN_SC, SLOT(onSingleStep()));
    d_dbgStepOver = dbgAction(this, tr("Step Over"), SHN_STEPOVER_SC, SLOT(onStepOver()));
    d_dbgStepOut = dbgAction(this, tr("Step Out"), SHN_STEPOUT_SC, SLOT(onStepOut()));

    createMods();
    createMod();
    createErrs();
    createXref();
    createLocals();
    createStack();
    createTerminal();
    createMixer();
    createTransport();
    createMenu();
    enableDbgMenu();

    setCentralWidget(d_tab);

    createMenuBar();

    s_oldHandler = qInstallMessageHandler(messageHander);

    QSettings s;
    const QRect screen = QApplication::desktop()->screenGeometry();
    resize( screen.width() - 20, screen.height() - 30 );
    if( s.value("Fullscreen").toBool() )
        showFullScreen();
    else
        showMaximized();
    const QVariant state = s.value( "DockState" );
    if( !state.isNull() )
        restoreState( state.toByteArray() );

    connect( d_pro,SIGNAL(sigRenamed()),this,SLOT(onCaption()) );
    connect( d_pro,SIGNAL(sigModified(bool)),this,SLOT(onCaption()) );
    onCaption();
}

Ide::~Ide()
{
    s_this = 0;
    stop();
    delete d_seq;
    delete d_dbg;
    delete d_synth;
}

void Ide::loadFile(const QString& path)
{
    QFileInfo info(path);
    if( info.isDir() )
        d_pro->initializeFromDir( path );
    else if( info.suffix() == "kan" )
    {
        d_pro->createNew();
        d_pro->addFile(info.absoluteFilePath());
        d_pro->setMain(info.baseName().toUtf8());
    }else
        d_pro->loadFrom(path);
    QDir::setCurrent(info.absolutePath());
    onCaption();
    compile();
    syncSound();
}

void Ide::logMessage(const QString& str, bool err)
{
    if( d_term == 0 )
        return;
    d_term->appendPlainText( err && !str.startsWith("ERR:") ? "ERR: " + str : str );
    d_term->verticalScrollBar()->setValue(d_term->verticalScrollBar()->maximum());
}

void Ide::onLogMessage(const QString& message, bool error)
{
    logMessage(message, error);
}

void Ide::closeEvent(QCloseEvent* event)
{
    QSettings s;
    s.setValue( "DockState", saveState() );
    const bool ok = checkSaved( tr("Quit Application"));
    event->setAccepted(ok);
    if( ok )
        stop();
}

void Ide::createTerminal()
{
    QDockWidget* dock = new QDockWidget( tr("Terminal"), this );
    dock->setObjectName("Terminal");
    dock->setAllowedAreas( Qt::AllDockWidgetAreas );
    dock->setFeatures( QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetClosable );
    d_term = new QPlainTextEdit(dock);
    d_term->setReadOnly(true);
    d_term->setMaximumBlockCount(10000);
    new LogPainter(d_term->document());
    dock->setWidget(d_term);
    addDockWidget( Qt::BottomDockWidgetArea, dock );
    new Gui::AutoShortcut( tr("CTRL+SHIFT+C"), this, d_term, SLOT(clear()) );
}

void Ide::createMods()
{
    QDockWidget* dock = new QDockWidget( tr("Modules"), this );
    dock->setObjectName("Modules");
    dock->setAllowedAreas( Qt::AllDockWidgetAreas );
    dock->setFeatures( QDockWidget::DockWidgetMovable );
    d_mods = new QTreeWidget(dock);
    d_mods->setHeaderHidden(true);
    d_mods->setExpandsOnDoubleClick(false);
    d_mods->setAlternatingRowColors(true);
    d_mods->setRootIsDecorated(false);
    dock->setWidget(d_mods);
    addDockWidget( Qt::LeftDockWidgetArea, dock );
    connect( d_mods, SIGNAL(itemDoubleClicked(QTreeWidgetItem*,int)),this,SLOT(onModsDblClicked(QTreeWidgetItem*,int)) );
}

void Ide::createMod()
{
    QDockWidget* dock = new QDockWidget( tr("Module"), this );
    dock->setObjectName("Module");
    dock->setAllowedAreas( Qt::AllDockWidgetAreas );
    dock->setFeatures( QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetClosable );
    QWidget* pane = new QWidget(dock);
    QVBoxLayout* vbox = new QVBoxLayout(pane);
    vbox->setMargin(0);
    vbox->setSpacing(0);
    d_modTitle = new QLabel(pane);
    d_modTitle->setMargin(2);
    d_modTitle->setWordWrap(true);
    vbox->addWidget(d_modTitle);
    d_mod = new QTreeWidget(dock);
    d_mod->setHeaderHidden(true);
    d_mod->setExpandsOnDoubleClick(false);
    d_mod->setAlternatingRowColors(true);
    vbox->addWidget(d_mod);
    dock->setWidget(pane);
    addDockWidget( Qt::LeftDockWidgetArea, dock );
    connect( d_mod, SIGNAL(itemDoubleClicked(QTreeWidgetItem*,int)),this,SLOT(onModDblClicked(QTreeWidgetItem*,int)) );
}

void Ide::createXref()
{
    QDockWidget* dock = new QDockWidget( tr("Xref"), this );
    dock->setObjectName("Xref");
    dock->setAllowedAreas( Qt::AllDockWidgetAreas );
    dock->setFeatures( QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetClosable );
    QWidget* pane = new QWidget(dock);
    QVBoxLayout* vbox = new QVBoxLayout(pane);
    vbox->setMargin(0);
    vbox->setSpacing(0);
    d_xrefTitle = new QLabel(pane);
    d_xrefTitle->setMargin(2);
    d_xrefTitle->setWordWrap(true);
    vbox->addWidget(d_xrefTitle);
    d_xref = new QTreeWidget(pane);
    d_xref->setAlternatingRowColors(true);
    d_xref->setHeaderHidden(true);
    d_xref->setAllColumnsShowFocus(true);
    d_xref->setRootIsDecorated(false);
    vbox->addWidget(d_xref);
    dock->setWidget(pane);
    addDockWidget( Qt::LeftDockWidgetArea, dock );
    connect(d_xref, SIGNAL(itemDoubleClicked(QTreeWidgetItem*,int)), this, SLOT(onXrefDblClicked()) );
}

static Declaration* moduleOf(Declaration* d)
{
    while( d && d->kind != Declaration::Module )
        d = d->outer;
    return d;
}

static QString declKindName(Declaration* d)
{
    switch( d->kind )
    {
    case Declaration::Field:
        return "Field";
    case Declaration::VarDecl:
    case Declaration::LocalDecl:
        return "Variable";
    case Declaration::ParamDecl:
        return "Parameter";
    case Declaration::TypeDecl:
        return "Type";
    case Declaration::ConstDecl:
        return "Const";
    case Declaration::Import:
        return "Import";
    case Declaration::Builtin:
        return "BuiltIn";
    case Declaration::EnvDecl:
        return "Environment";
    case Declaration::Procedure:
        return "Procedure";
    case Declaration::Process:
        return "Process";
    case Declaration::Module:
        return "Module";
    }
    return "???";
}

static bool lessSym(Symbol* lhs, Symbol* rhs)
{
    return lhs->pos.d_row < rhs->pos.d_row ||
            ( lhs->pos.d_row == rhs->pos.d_row && lhs->pos.d_col < rhs->pos.d_col );
}

void Ide::fillXref()
{
    Editor* edit = static_cast<Editor*>( d_tab->getCurrentTab() );
    if( edit == 0 )
    {
        d_xref->clear();
        d_xrefTitle->clear();
        return;
    }
    int line, col;
    edit->getCursorPosition( &line, &col );
    Symbol* hit = d_pro->findSymbolBySourcePos(edit->getPath(), line + 1, col + 1);
    if( hit == 0 )
    {
        edit->markNonTerms(SymList());
        return;
    }
    Project::File* f = d_pro->findFile(edit->getPath());
    Declaration* module = f ? f->d_mod : 0;
    Declaration* decl = hit->decl;

    d_xref->clear();
    d_xrefTitle->setText(QString("%1 '%2'").arg(declKindName(decl)).arg(decl->name.constData()));
    QFont bold = d_xref->font();
    bold.setBold(true);
    QTreeWidgetItem* cur = 0;
    const Project::UsageByMod usage = d_pro->getUsage(decl);
    for( int i = 0; i < usage.size(); i++ )
    {
        SymList syms = usage[i].second;
        std::sort( syms.begin(), syms.end(), lessSym );
        foreach( Symbol* s, syms )
        {
            QTreeWidgetItem* item = new QTreeWidgetItem(d_xref);
            item->setText( 0, QString("%1 (%2:%3%4)").arg(usage[i].first->name.constData())
                           .arg(s->pos.d_row).arg(s->pos.d_col).arg(s->kind == Symbol::DeclRef ? "" : " decl"));
            item->setToolTip( 0, item->text(0) );
            item->setData( 0, Qt::UserRole, QVariant::fromValue( s ) );
            item->setData( 1, Qt::UserRole, QVariant::fromValue( usage[i].first ) );
            if( usage[i].first != module )
                item->setForeground( 0, Qt::gray );
            if( s == hit )
            {
                item->setFont(0, bold);
                cur = item;
            }
        }
    }
    if( cur )
    {
        d_xref->scrollToItem(cur, QAbstractItemView::PositionAtCenter);
        d_xref->setCurrentItem(cur);
    }
    syncEditorMarks(decl, module);
}

void Ide::syncEditorMarks(Declaration* selected, Declaration* module)
{
    Editor* edit = static_cast<Editor*>( d_tab->getCurrentTab() );
    if( edit == 0 )
        return;
    Symbol* first = d_pro->getSymbolsOfModule(module);
    SymList marks;
    Symbol* s = first;
    while( s )
    {
        if( s->decl == selected )
            marks << s;
        s = s->next;
        if( s == first )
            break;
    }
    edit->markNonTerms(marks);
}

void Ide::gotoDecl(Declaration* d)
{
    if( d == 0 )
        return;
    if( d->kind == Declaration::Import )
    {
        Declaration* m = d->data.value<Import>().resolved;
        if( m )
            d = m;
    }
    Declaration* module = moduleOf(d);
    if( module == 0 || d->pos.d_row == 0 )
        return; // predeclared
    showEditor( module->data.value<ModuleData>().source, d->pos.d_row, d->pos.d_col, false, true );
}

void Ide::onCursor()
{
    fillXref();
}

void Ide::onXrefDblClicked()
{
    QTreeWidgetItem* item = d_xref->currentItem();
    if( item == 0 )
        return;
    Symbol* s = item->data(0,Qt::UserRole).value<Symbol*>();
    Declaration* module = item->data(1,Qt::UserRole).value<Declaration*>();
    if( s && module )
        showEditor( module->data.value<ModuleData>().source, s->pos.d_row, s->pos.d_col, false, true );
}

void Ide::createErrs()
{
    QDockWidget* dock = new QDockWidget( tr("Issues"), this );
    dock->setObjectName("Issues");
    dock->setAllowedAreas( Qt::AllDockWidgetAreas );
    dock->setFeatures( QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetClosable );
    d_errs = new QTreeWidget(dock);
    d_errs->setSizePolicy(QSizePolicy::MinimumExpanding,QSizePolicy::Preferred);
    d_errs->setAlternatingRowColors(true);
    d_errs->setHeaderHidden(true);
    d_errs->setSortingEnabled(false);
    d_errs->setAllColumnsShowFocus(true);
    d_errs->setRootIsDecorated(false);
    d_errs->setColumnCount(3);
    d_errs->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    d_errs->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    d_errs->header()->setSectionResizeMode(2, QHeaderView::Stretch);
    dock->setWidget(d_errs);
    addDockWidget( Qt::BottomDockWidgetArea, dock );
    connect(d_errs, SIGNAL(itemDoubleClicked(QTreeWidgetItem*,int)), this, SLOT(onErrorsDblClicked()) );
    connect( new QShortcut( tr("ESC"), this ), SIGNAL(activated()), dock, SLOT(hide()) );
}

void Ide::createStack()
{
    QDockWidget* dock = new QDockWidget( tr("Stack"), this );
    dock->setVisible(false);
    dock->setObjectName("Stack");
    dock->setAllowedAreas( Qt::AllDockWidgetAreas );
    dock->setFeatures( QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetClosable );
    d_stack = new QTreeWidget(dock);
    d_stack->setHeaderHidden(true);
    d_stack->setAlternatingRowColors(true);
    d_stack->setRootIsDecorated(false);
    d_stack->setColumnCount(4); // Level, Name, Pos, Source
    d_stack->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    d_stack->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    d_stack->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    d_stack->header()->setSectionResizeMode(3, QHeaderView::Stretch);
    dock->setWidget(d_stack);
    addDockWidget( Qt::RightDockWidgetArea, dock );
    connect( d_stack, SIGNAL(itemDoubleClicked(QTreeWidgetItem*,int)),this,SLOT(onStackDblClicked(QTreeWidgetItem*,int)) );
}

void Ide::createLocals()
{
    QDockWidget* dock = new QDockWidget( tr("Locals"), this );
    dock->setVisible(false);
    dock->setObjectName("Locals");
    dock->setAllowedAreas( Qt::AllDockWidgetAreas );
    dock->setFeatures( QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetClosable );
    d_locals = new QTreeWidget(dock);
    d_locals->setHeaderHidden(true);
    d_locals->setAlternatingRowColors(true);
    d_locals->setRootIsDecorated(false);
    d_locals->setColumnCount(2); // Name, Value
    d_locals->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    d_locals->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    dock->setWidget(d_locals);
    addDockWidget( Qt::RightDockWidgetArea, dock );
}

void Ide::createMixer()
{
    QDockWidget* dock = new QDockWidget( tr("Mixer"), this );
    dock->setObjectName("Mixer");
    dock->setAllowedAreas( Qt::AllDockWidgetAreas );
    dock->setFeatures( QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetClosable );
    d_mixer = new Mixer(d_synth, d_seq, &d_pro->sound(), dock);
    connect(d_mixer, SIGNAL(masterChanged(float)), this, SLOT(onMixerMaster(float)));
    connect(d_mixer, SIGNAL(changed()), this, SLOT(onMixerChanged()));
    QScrollArea* sa = new QScrollArea(dock);
    sa->setWidget(d_mixer);
    sa->setWidgetResizable(true);
    sa->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    dock->setWidget(sa);
    addDockWidget( Qt::RightDockWidgetArea, dock );

    QToolBar* tb = addToolBar(tr("Master"));
    tb->setObjectName("MasterBar");
    tb->setMovable(false);
    tb->addWidget(new QLabel(tr(" Master "), tb));
    d_masterSlider = new QSlider(Qt::Horizontal, tb);
    d_masterSlider->setRange(0, 200);
    d_masterSlider->setValue(int(SoundSettings::global().master * 100));
    d_masterSlider->setFixedWidth(120);
    d_masterSlider->setToolTip(tr("master volume"));
    connect(d_masterSlider, SIGNAL(valueChanged(int)), this, SLOT(onMasterSlider(int)));
    tb->addWidget(d_masterSlider);
    d_muteAction = tb->addAction(tr("Mute"));
    d_muteAction->setCheckable(true);
    connect(d_muteAction, SIGNAL(toggled(bool)), this, SLOT(onMute(bool)));
}

void Ide::createTransport()
{
    QToolBar* tb = addToolBar(tr("Transport"));
    tb->setObjectName("TransportBar");
    tb->setMovable(false);
    tb->addAction(style()->standardIcon(QStyle::SP_MediaPlay), tr("Play"), this, SLOT(onPlay()));
    d_pauseAct = tb->addAction(style()->standardIcon(QStyle::SP_MediaPause), tr("Pause"), this, SLOT(onPause()));
    d_pauseAct->setCheckable(true);
    d_dbgAbort->setIcon(style()->standardIcon(QStyle::SP_MediaStop));
    tb->addAction(d_dbgAbort);
    d_timeLabel = new QLabel(tb);
    tb->addWidget(d_timeLabel);
    d_timeBar = new QSlider(Qt::Horizontal, tb);
    TimeBarStyle* st = new TimeBarStyle();
    st->setParent(d_timeBar);
    d_timeBar->setStyle(st);
    d_timeBar->setTracking(false);
    d_timeBar->setMinimumWidth(240);
    d_timeBar->setRange(0, 0);
    d_timeBar->setContextMenuPolicy(Qt::CustomContextMenu);
    d_timeBar->installEventFilter(this);
    connect(d_timeBar, SIGNAL(sliderReleased()), this, SLOT(onSeek()));
    connect(d_timeBar, SIGNAL(sliderMoved(int)), this, SLOT(onTimeBarMoved(int)));
    tb->addWidget(d_timeBar);
    updateTimeBar();
}

void Ide::updateTimeBar()
{
    if( d_timeBar == 0 )
        return;
    const QByteArray piece = d_mode != Idle ? d_extentPiece : currentPiece(false);
    const bool known = !piece.isEmpty() && piece == d_extentPiece && !d_extentKey.isEmpty();
    double pos = d_startMs;
    if( d_mode != Idle && d_clock )
        pos = d_seq->msAt(d_clock->currentTick());
    if( !known )
    {
        pos = 0;
        d_timeBar->setRange(0, 0);
        d_timeBar->setValue(0);
    }else if( d_timeBar->isSliderDown() )
        pos = d_timeBar->sliderPosition() * 100.0;
    else
    {
        d_timeBar->setMaximum(known ? int(d_extentMs / 100.0) : 0);
        d_timeBar->setValue(int(pos / 100.0));
    }
    QString len = "--:--";
    if( known )
        len = d_bounded ? formatTime(d_extentMs) : tr("open (%1)").arg(formatTime(d_extentMs));
    d_timeLabel->setText(QString(" %1 / %2 ").arg(formatTime(qMin(pos, d_extentMs))).arg(len));
    QString tip;
    if( !known )
        tip = tr("play the piece once to measure its length");
    else if( d_interactive )
        tip = tr("the piece uses live input (MIDIIN, RATE) and cannot be positioned");
    else if( !d_bounded )
        tip = tr("the piece did not end within %1; the bar is unbounded").arg(formatTime(d_extentMs));
    else
        tip = tr("click or drag to move the play position");
    d_timeBar->setToolTip(tip);
    d_timeBar->setEnabled(known && !d_interactive && d_mode != Debugging);
    d_pauseAct->setEnabled(d_mode != Idle);
    d_pauseAct->setChecked(d_paused);
}

QString Ide::timeBarToolTip(int value) const
{
    QString tip = d_timeBar->toolTip();
    if( d_timeBar->maximum() > 0 )
        tip = formatTime(value * 100.0) + "\n" + tip;
    return tip;
}

bool Ide::eventFilter(QObject* watched, QEvent* event)
{
    if( watched == d_timeBar &&
        (event->type() == QEvent::ToolTip ||
         (event->type() == QEvent::MouseMove && QToolTip::isVisible())) )
    {
        QPoint globalPos;
        QPoint localPos;
        if( event->type() == QEvent::ToolTip )
        {
            QHelpEvent* help = static_cast<QHelpEvent*>(event);
            globalPos = help->globalPos();
            localPos = help->pos();
        }else
        {
            QMouseEvent* mouse = static_cast<QMouseEvent*>(event);
            globalPos = d_timeBar->mapToGlobal(mouse->pos());
            localPos = mouse->pos();
        }
        int value = 0;
        if( d_timeBar->maximum() > 0 )
        {
            QStyleOptionSlider opt;
            opt.initFrom(d_timeBar);
            opt.orientation = d_timeBar->orientation();
            opt.minimum = d_timeBar->minimum();
            opt.maximum = d_timeBar->maximum();
            opt.sliderPosition = d_timeBar->sliderPosition();
            opt.sliderValue = d_timeBar->value();
            opt.upsideDown = false;
            opt.subControls = QStyle::SC_All;
            const QRect groove = d_timeBar->style()->subControlRect(QStyle::CC_Slider, &opt,
                                                                     QStyle::SC_SliderGroove, d_timeBar);
            value = QStyle::sliderValueFromPosition(opt.minimum, opt.maximum,
                localPos.x() - groove.left(), groove.width(), opt.upsideDown);
        }
        QToolTip::showText(globalPos, timeBarToolTip(value), d_timeBar);
        if( event->type() == QEvent::ToolTip )
            return true;
    }
    return QMainWindow::eventFilter(watched, event);
}

QByteArray Ide::currentPiece(bool ask)
{
    const Project::FileList files = d_pro->getFileList();
    QList<QByteArray> candidates;
    foreach( Project::File* file, files )
    {
        if( file == 0 || file->d_mod == 0 )
            continue;
        bool imported = false;
        foreach( Project::File* importer, files )
        {
            if( importer == 0 || importer->d_mod == 0 || importer == file )
                continue;
            Declaration* imp = importer->d_mod->link;
            while( imp && imp->kind == Declaration::Import )
            {
                const Import info = imp->data.value<Import>();
                if( info.resolved == file->d_mod )
                {
                    imported = true;
                    break;
                }
                imp = imp->getNext();
            }
            if( imported )
                break;
        }
        if( !imported && !candidates.contains(file->d_mod->name) )
            candidates << file->d_mod->name;
    }
    std::sort(candidates.begin(), candidates.end());

    Editor* edit = static_cast<Editor*>(d_tab->getCurrentTab());
    Project::File* file = edit ? d_pro->findFile(edit->getPath()) : 0;
    if( file && file->d_mod && candidates.contains(file->d_mod->name) )
    {
        d_lastPiece = file->d_mod->name;
        return d_lastPiece;
    }

    const QByteArray main = d_pro->getMain();
    if( !main.isEmpty() && d_pro->findModule(main) )
    {
        d_lastPiece = main;
        return main;
    }
    if( candidates.contains(d_lastPiece) )
        return d_lastPiece;
    if( candidates.size() == 1 )
        return candidates.first();
    if( !ask || candidates.isEmpty() )
        return QByteArray();

    QStringList names;
    foreach( const QByteArray& candidate, candidates )
        names << QString::fromUtf8(candidate);
    bool ok = false;
    const QString choice = QInputDialog::getItem(this, tr("Choose Piece"),
        tr("The project has several pieces. Which one?"), names, 0, false, &ok);
    if( !ok || choice.isEmpty() )
        return QByteArray();
    d_lastPiece = choice.toUtf8();
    return d_lastPiece;
}

void Ide::measure(const QByteArray& module)
{
    // runs the piece muted to its end; repeated only if the bytecode, seed or parameters change
    d_seq->setSynthActive(false);
    const QString piece = QDir(d_pro->getBuildDir(true)).absoluteFilePath(QString::fromUtf8(module) + ".luabc");
    QCryptographicHash h(QCryptographicHash::Md5);
    h.addData(module);
    h.addData(piece.toUtf8());
    h.addData(QByteArray::number(d_pro->getSeed()));
    QMap<QByteArray,QByteArray> params = d_pro->getParamMap();
    QMap<QByteArray,QByteArray>::const_iterator i;
    for( i = params.begin(); i != params.end(); ++i )
        h.addData(i.key() + "=" + i.value() + ";");
    const QFileInfoList mods = QFileInfo(piece).absoluteDir().entryInfoList(QStringList() << "*.luabc", QDir::Files);
    foreach( const QFileInfo& m, mods )
    {
        QFile f(m.absoluteFilePath());
        if( f.open(QIODevice::ReadOnly) )
            h.addData(m.fileName().toUtf8() + f.readAll());
    }
    const QByteArray key = h.result();
    if( key == d_extentKey && module == d_extentPiece )
        return;
    Sequencer::Extent x;
    x.ms = s_maxMs;
    if( d_seq->init(d_pro->getSeed(), params) )
    {
        MeasureShell shell(10000);
        lua()->setPrintToStdout(false);
        lua()->setJit(false); // count hooks don't reach compiled traces
        lua()->setDbgShell(&shell);
        lua()->setAliveSignal(true);
        if( d_seq->begin(piece) )
            d_seq->measure(s_maxMs, 3000, x);
        lua()->setDbgShell(0);
        if( x.ms <= 0 )
            x.ms = s_maxMs;
    }
    d_extentKey = key;
    d_extentPiece = module;
    d_extentMs = x.ms;
    d_bounded = x.bounded;
    d_interactive = x.interactive;
    if( d_startMs >= d_extentMs )
        d_startMs = 0;
}

void Ide::setPaused(bool on)
{
    if( d_mode == Idle )
        on = false;
    if( on == d_paused )
    {
        updateTimeBar();
        return;
    }
    d_paused = on;
    if( d_renderer )
        d_renderer->setPaused(on);
    if( d_midi )
        d_midi->setPaused(on);
    updateTimeBar();
    logMessage(on ? tr("paused at %1").arg(d_timeLabel->text().section('/', 0, 0).trimmed()) : tr("continued"));
}

void Ide::onPause()
{
    setPaused(!d_paused);
}

void Ide::onSeek()
{
    const double ms = d_timeBar->sliderPosition() * 100.0;
    if( d_mode == Idle )
    {
        d_startMs = ms;
        updateTimeBar();
        return;
    }
    if( d_mode != Playing || d_interactive )
        return;
    const bool paused = d_paused;
    d_seeking = true;
    stop();
    d_startMs = ms;
    start(false, false);
    d_seeking = false;
    if( paused )
        setPaused(true);
    updateTimeBar();
}

void Ide::onTimeBarMoved(int value)
{
    updateTimeBar();
    QToolTip::showText(QCursor::pos(), timeBarToolTip(value), d_timeBar);
}

void Ide::createMenu()
{
    Gui::AutoMenu* pop = new Gui::AutoMenu( d_mods, true );
    pop->addCommand( "Show File", this, SLOT(onOpenFile()) );
    pop->addSeparator();
    pop->addCommand( "New Project", this, SLOT(onNewPro()), tr("CTRL+N"), false );
    pop->addCommand( "Open Project...", this, SLOT(onOpenPro()), tr("CTRL+O"), false );
    pop->addCommand( "Save Project", this, SLOT(onSavePro()), tr("CTRL+SHIFT+S"), false );
    pop->addCommand( "Save Project as...", this, SLOT(onSaveAs()) );
    pop->addSeparator();
    pop->addCommand( "New Module...", this, SLOT(onNewModule()), tr("CTRL+SHIFT+N"), false );
    pop->addCommand( "Add existing Modules...", this, SLOT(onAddFiles()) );
    pop->addCommand( "Remove Module...", this, SLOT(onRemoveFile()) );
    pop->addCommand( "Set Main Module", this, SLOT(onSetMain()) );
    pop->addSeparator();
    pop->addCommand( "Compile", this, SLOT(onCompile()), tr("CTRL+T"), false );
    pop->addCommand( "Compile && Generate", this, SLOT(onGenerate()), tr("CTRL+SHIFT+T"), false );
    pop->addCommand( "Export MIDI File...", this, SLOT(onExportMidi()), tr("CTRL+E"), false );
    pop->addCommand( "Export WAV File...", this, SLOT(onExportWav()), tr("CTRL+SHIFT+E"), false );
    pop->addCommand( "Analyze Level...", this, SLOT(onAnalyzeLevel()) );
    addPlayMenu(pop);
    addDebugMenu(pop);
    addTopCommands(pop);

    new Gui::AutoShortcut( tr("CTRL+O"), this, this, SLOT(onOpenPro()) );
    new Gui::AutoShortcut( tr("CTRL+N"), this, this, SLOT(onNewPro()) );
    new Gui::AutoShortcut( tr("CTRL+SHIFT+N"), this, this, SLOT(onNewModule()) );
    new Gui::AutoShortcut( tr("CTRL+SHIFT+S"), this, this, SLOT(onSavePro()) );
    new Gui::AutoShortcut( tr("CTRL+S"), this, this, SLOT(onSaveFile()) );
    new Gui::AutoShortcut( tr("CTRL+R"), this, this, SLOT(onPlay()) );
    new Gui::AutoShortcut( tr("CTRL+D"), this, this, SLOT(onDebug()) );
    new Gui::AutoShortcut( tr("CTRL+T"), this, this, SLOT(onCompile()) );
    new Gui::AutoShortcut( tr("CTRL+SHIFT+T"), this, this, SLOT(onGenerate()) );
    new Gui::AutoShortcut( tr("CTRL+E"), this, this, SLOT(onExportMidi()) );
    new Gui::AutoShortcut( tr("CTRL+SHIFT+E"), this, this, SLOT(onExportWav()) );
    new Gui::AutoShortcut( tr(SHN_GOBACK_SC), this, this, SLOT(handleGoBack()) );
    new Gui::AutoShortcut( tr(SHN_GOFWD_SC), this, this, SLOT(handleGoForward()) );
    new Gui::AutoShortcut( tr(SHN_TOGBP_SC), this, this, SLOT(onToggleBreakPt()) );
}

void Ide::createMenuBar()
{
    Gui::AutoMenu* pop = new Gui::AutoMenu( tr("File"), this );
    pop->addCommand( "New Project", this, SLOT(onNewPro()), tr("CTRL+N"), false );
    pop->addCommand( "Open Project...", this, SLOT(onOpenPro()), tr("CTRL+O"), false );
    pop->addCommand( "Save Project", this, SLOT(onSavePro()), tr("CTRL+SHIFT+S"), false );
    pop->addCommand( "Save Project as...", this, SLOT(onSaveAs()) );
    pop->addSeparator();
    pop->addCommand( "Save", this, SLOT(onSaveFile()), tr("CTRL+S"), false );
    pop->addCommand( "Export MIDI File...", this, SLOT(onExportMidi()) );
    pop->addCommand( "Export WAV File...", this, SLOT(onExportWav()), tr("CTRL+SHIFT+E"), false );
    pop->addCommand( "Analyze Level...", this, SLOT(onAnalyzeLevel()) );
    pop->addSeparator();
    pop->addAction(tr("Quit"),qApp,SLOT(quit()), tr("CTRL+Q") );

    pop = new Gui::AutoMenu( tr("Project"), this );
    pop->addCommand( "New Module...", this, SLOT(onNewModule()), tr("CTRL+SHIFT+N"), false );
    pop->addCommand( "Add existing Modules...", this, SLOT(onAddFiles()) );
    pop->addCommand( "Remove Module...", this, SLOT(onRemoveFile()) );
    pop->addCommand( "Set Main Module", this, SLOT(onSetMain()) );
    pop->addSeparator();
    pop->addCommand( "Set Seed...", this, SLOT(onSetSeed()) );
    pop->addCommand( "Set Parameters...", this, SLOT(onSetParams()) );
    pop->addCommand( "Sounds...", this, SLOT(onSounds()) );
    pop->addCommand( "Set MIDI Port...", this, SLOT(onSetMidiPort()) );
    pop->addCommand( "Settings...", this, SLOT(onSettings()) );

    pop = new Gui::AutoMenu( tr("Build && Play"), this );
    pop->addCommand( "Compile", this, SLOT(onCompile()), tr("CTRL+T"), false );
    pop->addCommand( "Compile && Generate", this, SLOT(onGenerate()), tr("CTRL+SHIFT+T"), false );
    pop->addSeparator();
    pop->addCommand( "Play", this, SLOT(onPlay()), tr("CTRL+R"), false );
    pop->addCommand( "Play with Debugger", this, SLOT(onDebug()), tr("CTRL+D"), false );
    pop->addAction( d_dbgAbort );
    pop->addSeparator();
    pop->addCommand( "Export MIDI File...", this, SLOT(onExportMidi()), tr("CTRL+E"), false );
    pop->addCommand( "Export WAV File...", this, SLOT(onExportWav()), tr("CTRL+SHIFT+E"), false );
    pop->addCommand( "Analyze Level...", this, SLOT(onAnalyzeLevel()) );

    pop = new Gui::AutoMenu( tr("Debug"), this );
    pop->addCommand( "Toggle Breakpoint", this, SLOT(onToggleBreakPt()), tr(SHN_TOGBP_SC), false);
    pop->addAction( d_dbgStepIn );
    pop->addAction( d_dbgStepOver );
    pop->addAction( d_dbgStepOut );
    pop->addAction( d_dbgBreak );
    pop->addAction( d_dbgContinue );

    pop = new Gui::AutoMenu( tr("Window"), this );
    pop->addCommand( tr("Next Tab"), d_tab, SLOT(onDocSelect()), tr(SHN_NEXTDOC_SC) );
    pop->addCommand( tr("Previous Tab"), d_tab, SLOT(onDocSelect()), tr(SHN_PREVDOC_SC) );
    pop->addCommand( tr("Close Tab"), d_tab, SLOT(onCloseDoc()), tr("CTRL+W") );
    pop->addCommand( tr("Close All"), d_tab, SLOT(onCloseAll()) );
    pop->addSeparator();
    pop->addCommand( "Go Back", this, SLOT(handleGoBack()), tr(SHN_GOBACK_SC), false );
    pop->addCommand( "Go Forward", this, SLOT(handleGoForward()), tr(SHN_GOFWD_SC), false );
    pop->addSeparator();
    pop->addCommand( "Show Fullscreen", this, SLOT(onFullScreen()) );
    pop->addSeparator();
    QMenu* sub2 = createPopupMenu();
    sub2->setTitle( tr("Show Window") );
    pop->addMenu( sub2 );

    pop = new Gui::AutoMenu( tr("Help"), this );
    pop->addCommand( "&About this application...", this, SLOT(onAbout()) );
}

void Ide::addTopCommands(Gui::AutoMenu* pop)
{
    Q_ASSERT( pop != 0 );
    pop->addSeparator();
    pop->addCommand( "Go Back", this, SLOT(handleGoBack()), tr(SHN_GOBACK_SC), false );
    pop->addCommand( "Go Forward", this, SLOT(handleGoForward()), tr(SHN_GOFWD_SC), false );
    pop->addSeparator();
    pop->addAutoCommand( "Set &Font...", SLOT(handleSetFont()) );
    pop->addAutoCommand( "Show &Linenumbers", SLOT(handleShowLinenumbers()) );
    pop->addCommand( "Show Fullscreen", this, SLOT(onFullScreen()) );
    pop->addSeparator();
    pop->addAction(tr("Quit"),qApp,SLOT(quit()) );
}

void Ide::addPlayMenu(Gui::AutoMenu* pop)
{
    pop->addSeparator();
    pop->addCommand( "Play", this, SLOT(onPlay()), tr("CTRL+R"), false );
    pop->addCommand( "Play with Debugger", this, SLOT(onDebug()), tr("CTRL+D"), false );
    pop->addAction( d_dbgAbort );
}

void Ide::addDebugMenu(Gui::AutoMenu* pop)
{
    Gui::AutoMenu* sub = new Gui::AutoMenu(tr("Debugger"), this, false );
    pop->addMenu(sub);
    sub->addCommand( "Toggle Breakpoint", this, SLOT(onToggleBreakPt()), tr(SHN_TOGBP_SC), false);
    sub->addAction( d_dbgStepIn );
    sub->addAction( d_dbgStepOver );
    sub->addAction( d_dbgStepOut );
    sub->addAction( d_dbgBreak );
    sub->addAction( d_dbgContinue );
}

void Ide::createMenu(Ide::Editor* edit)
{
    Gui::AutoMenu* pop = new Gui::AutoMenu( edit, true );
    pop->addCommand( "Save", this, SLOT(onSaveFile()), tr("CTRL+S"), false );
    pop->addSeparator();
    pop->addCommand( "Compile", this, SLOT(onCompile()), tr("CTRL+T"), false );
    addPlayMenu(pop);
    addDebugMenu(pop);
    pop->addSeparator();
    pop->addCommand( "Undo", edit, SLOT(handleEditUndo()), tr("CTRL+Z"), true );
    pop->addCommand( "Redo", edit, SLOT(handleEditRedo()), tr("CTRL+Y"), true );
    pop->addSeparator();
    pop->addCommand( "Cut", edit, SLOT(handleEditCut()), tr("CTRL+X"), true );
    pop->addCommand( "Copy", edit, SLOT(handleEditCopy()), tr("CTRL+C"), true );
    pop->addCommand( "Paste", edit, SLOT(handleEditPaste()), tr("CTRL+V"), true );
    pop->addSeparator();
    pop->addCommand( "Find...", edit, SLOT(handleFind()), tr("CTRL+F"), true );
    pop->addCommand( "Find again", edit, SLOT(handleFindAgain()), tr("F3"), true );
    pop->addCommand( "Replace...", edit, SLOT(handleReplace()) );
    pop->addSeparator();
    pop->addCommand( "&Goto...", edit, SLOT(handleGoto()), tr("CTRL+G"), true );
    pop->addSeparator();
    pop->addCommand( "Indent", edit, SLOT(handleIndent()) );
    pop->addCommand( "Unindent", edit, SLOT(handleUnindent()) );
    pop->addCommand( "Fix Indents", edit, SLOT(handleFixIndent()) );
    pop->addCommand( "Set Indentation Level...", edit, SLOT(handleSetIndent()) );
    pop->addSeparator();
    pop->addCommand( "Print...", edit, SLOT(handlePrint()), tr("CTRL+P"), true );
    pop->addCommand( "Export PDF...", edit, SLOT(handleExportPdf()), tr("CTRL+SHIFT+P"), true );
    addTopCommands(pop);
}

Lua::Engine3* Ide::lua() const
{
    return d_seq ? d_seq->getEngine() : 0;
}

bool Ide::checkSaved(const QString& title)
{
    if( d_pro->isDirty() )
    {
        switch( QMessageBox::critical( this, title, tr("The project has not been saved; do you want to save it?"),
                               QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel, QMessageBox::Yes ) )
        {
        case QMessageBox::Yes:
            if( !d_pro->getProjectPath().isEmpty() )
                return d_pro->save();
            else
            {
                const QString path = QFileDialog::getSaveFileName( this, title, QString(), "Shannon Project (*.shnpro)" );
                if( path.isEmpty() )
                    return false;
                QDir::setCurrent(QFileInfo(path).absolutePath());
                return d_pro->saveTo(path);
            }
        case QMessageBox::No:
            return true;
        default:
            return false;
        }
    }
    for( int i = 0; i < d_tab->count(); i++ )
    {
        Editor* e = static_cast<Editor*>( d_tab->widget(i) );
        if( e->isModified() )
            e->saveToFile( e->getPath() );
    }
    return true;
}

bool Ide::compile(bool doGenerate)
{
    for( int i = 0; i < d_tab->count(); i++ )
    {
        Editor* e = static_cast<Editor*>( d_tab->widget(i) );
        Project::File* f = d_pro->findFile( e->getPath() );
        if( f == 0 )
            continue;
        if( e->isModified() )
            f->d_cache = e->toPlainText().toUtf8();
        else
            f->d_cache.clear();
    }
    bool res = d_pro->parse();
    if( res && doGenerate )
        res = generate();
    onErrors();
    fillMods();
    fillModule(0);
    onTabChanged();
    return res;
}

bool Ide::generate()
{
    const QString path = d_pro->getBuildDir(true);
    QDir dir(path);
    if( !dir.exists() && !dir.mkpath(path) )
    {
        d_pro->addError(tr("cannot create build directory %1").arg(path), RowCol(), QString());
        return false;
    }
    foreach( const QString& old, dir.entryList(QStringList() << "*.luabc", QDir::Files) )
        dir.remove(old);
    bool res = true;
    foreach( Declaration* m, d_pro->getDependencyOrder() )
    {
        QFile out( dir.absoluteFilePath(QString::fromUtf8(m->name) + ".luabc") );
        if( !out.open(QIODevice::WriteOnly) )
        {
            d_pro->addError(tr("cannot write %1").arg(out.fileName()), RowCol(), QString());
            return false;
        }
        LjbcGen gen;
        if( !gen.translate(m, &out) )
        {
            foreach( const LjbcGen::Error& e, gen.getErrors() )
                d_pro->addError(e.msg, e.pos, e.path);
            res = false;
        }
    }
    return res;
}

bool Ide::start(bool debug, bool recompile)
{
    if( d_mode != Idle )
        return false;
    d_lateBlocks = 0;
    if( recompile && !compile(true) )
    {
        logMessage(tr("compiler errors; nothing to play"), true);
        return false;
    }
    const QByteArray main = currentPiece(true);
    if( main.isEmpty() || d_pro->findModule(main) == 0 )
    {
        logMessage(tr("no piece to play/export"), true);
        return false;
    }

    const QStringList fontPaths = d_pro->getFonts(true);
    QStringList warnings;
    if( !d_synth->load(fontPaths, s_rate, &warnings) )
    {
        logMessage(tr("cannot load embedded default soundfont"), true);
        return false;
    }
    if( !d_soundIndex.load(fontPaths, &warnings) )
    {
        logMessage(tr("cannot load embedded default soundfont"), true);
        return false;
    }
    foreach( const QString& warning, warnings )
        logMessage(warning, true);
    d_seq->setSoundSettings(&d_soundIndex, &d_pro->sound());
    d_seq->setSynthActive(false);
    d_pro->sound().applyReverbTo(d_synth);
    applyMasterGain();
    const bool play = d_synth->isLoaded();
    const int midiPort = d_pro->getMidiPort();
    if( !play && midiPort == -2 )
    {
        logMessage(tr("set a soundfont or a MIDI port first"), true);
        return false;
    }

    d_seq->clearSinks();
    const QString piece = QDir(d_pro->getBuildDir(true)).absoluteFilePath(QString::fromUtf8(main) + ".luabc");
    measure(main);
    if( debug || d_interactive )
        d_startMs = 0;
    if( !d_seq->init(d_pro->getSeed(), d_pro->getParamMap()) )
    {
        logMessage(d_seq->lastError(), true);
        return false;
    }
    d_seq->setSynthActive(play);
    connect( lua(), SIGNAL(onNotify(int,QByteArray,int)),this,SLOT(onLuaNotify(int,QByteArray,int)) );
    lua()->setPrintToStdout(false);
    lua()->setDbgShell(d_dbg);
    lua()->setAliveSignal(true);
    if( debug )
    {
        d_mode = Debugging;
        QHash<QString,QSet<quint32> >::const_iterator i;
        for( i = d_breaks.begin(); i != d_breaks.end(); ++i )
            foreach( quint32 l, i.value() )
                lua()->addBreak(i.key().toUtf8(), l);
        lua()->hideSource("Shannon");
        lua()->setDebug(true);
        lua()->runToBreakPoint();
    }else
    {
        d_mode = Playing;
        lua()->setJit(false); // hooks don't reach compiled traces
        lua()->setInterruptible(true);
    }
    d_inAdvance = true;
    bool ok = d_seq->begin(piece);
    d_inAdvance = false;
    if( !ok || d_stopPending )
    {
        if( !ok && !lua()->isAborted() )
        {
            if( luaRuntimeMessage(d_seq->lastError(), QString()) )
                onErrors();
            logMessage(d_seq->lastError(), true);
        }
        stop();
        return false;
    }

    d_audioQ = new EventQueue();
    d_midiQ = new EventQueue();
    d_renderer = new Renderer(d_synth, d_audioQ, d_seq->ppq());
    d_audio = new AudioOut();
    d_midi = new MidiOut(d_midiQ, d_seq->ppq());
    d_seq->setRateHandler(rateHandler, this);
    if( play )
    {
        d_seq->addSink(d_audioQ);
        d_clock = new RendererClock(d_renderer);
    }
    if( midiPort != -2 )
    {
        if( !d_midi->open(midiPort) )
        {
            logMessage(d_midi->lastError(), true);
            stop();
            return false;
        }
        d_seq->addSink(d_midiQ);
        if( d_clock == 0 )
            d_clock = new MidiClock(d_midi);
    }

    if( !debug )
        d_player = new Player(d_seq, d_clock, d_pro->sound().lookahead);
    d_inAdvance = true;
    if( d_startMs > 0 )
    {
        ok = d_seq->skipTo(d_startMs);
        d_renderer->setStartTick(d_seq->lastTick());
        d_midi->setStartTick(d_seq->lastTick());
    }
    ok = ok && !d_stopPending && d_seq->advance(d_seq->lastTick() + 1); // prime the queues before the clocks start
    d_inAdvance = false;
    if( !ok || d_stopPending )
    {
        if( !ok )
            luaRuntimeMessage(d_seq->lastError(), QString());
        stop();
        onErrors();
        return false;
    }
    if( d_mixer )
        d_mixer->sync();
    if( d_player )
    {
        // the shell must only be called from the GUI thread
        lua()->setAliveSignal(false);
        lua()->setDbgShell(0);
        d_player->start();
    }
    if( play )
    {
        d_lateLog.start();
        if( !d_audio->open(d_renderer, s_rate, 256, d_nullAudio) )
        {
            logMessage(d_audio->lastError(), true);
            stop();
            return false;
        }
    }
    if( midiPort != -2 )
        d_midi->start();
    logMessage(tr("playing %1%2%3%4").arg(main.constData()).arg(debug ? " with debugger" : "")
               .arg(d_startMs > 0 ? " from " + formatTime(d_startMs) : QString())
               .arg(play ? " on " + d_audio->deviceName() : QString()));
    d_timer->start();
    enableDbgMenu();
    updateTimeBar();
    return true;
}

void Ide::stop()
{
    if( d_mode == Idle && d_renderer == 0 )
        return;
    if( d_inAdvance )
    {
        // called from a nested event loop while LuaJIT waits at a break or alive signal
        d_stopPending = true;
        if( lua() )
            lua()->terminate(true);
        return;
    }
    d_timer->stop();
    if( d_player )
    {
        if( d_player->isRunning() && lua() )
            lua()->terminate(true); // the interruptible hook also stops loops without WAIT
        d_player->stop();
        if( d_player->hasError() && !lua()->isAborted() )
            logMessage(d_player->lastError(), true);
        delete d_player;
        d_player = 0;
    }
    if( lua() )
    {
        lua()->setDbgShell(0);
        lua()->setDebug(false);
    }
    if( d_midi )
        d_midi->close();
    if( d_audio )
    {
        d_audio->close();
        d_lateBlocks += d_audio->takeLateBlocks();
        if( d_lateBlocks > 0 )
        {
#ifdef _DEBUG
            const QString hint = tr(" (Debug build)");
#else
            const QString hint;
#endif
            logMessage(tr("audio: %1 blocks rendered too late during playback%2")
                       .arg(d_lateBlocks).arg(hint), true);
        }
    }
    d_synth->allSoundOff();
    d_seq->clearSinks();
    delete d_clock;
    d_clock = 0;
    delete d_midi;
    d_midi = 0;
    delete d_audio;
    d_audio = 0;
    delete d_renderer;
    d_renderer = 0;
    delete d_audioQ;
    d_audioQ = 0;
    delete d_midiQ;
    d_midiQ = 0;
    d_mode = Idle;
    d_stopPending = false;
    d_paused = false;
    removePosMarkers();
    enableDbgMenu();
    if( !d_seeking )
    {
        d_startMs = 0;
        logMessage(tr("stopped"));
    }
    updateTimeBar();
}

void Ide::onTick()
{
    if( d_audio && d_audio->isOpen() )
    {
        const int late = d_audio->takeLateBlocks();
        if( late > 0 )
        {
            d_lateBlocks += late;
            if( d_lateLog.elapsed() >= 2000 )
            {
#ifdef _DEBUG
                const QString hint = tr(" (Debug build)");
#else
                const QString hint;
#endif
                logMessage(tr("audio: %1 blocks rendered too late%2")
                           .arg(d_lateBlocks).arg(hint), true);
                d_lateLog.restart();
            }
        }
    }
    if( d_inAdvance )
        return;
    if( d_mode == Debugging && !d_seq->isFinished() )
    {
        const double ticksPerMs = double(d_seq->ppq()) * 1000.0 / double(d_seq->usPerQuarter());
        const quint32 target = d_clock->currentTick() + quint32(d_pro->sound().lookahead * ticksPerMs);
        d_inAdvance = true;
        const bool ok = d_seq->advance(target);
        d_inAdvance = false;
        if( d_stopPending )
        {
            stop();
            return;
        }
        if( !ok )
        {
            if( !lua()->isAborted() )
            {
                logMessage(d_seq->lastError(), true);
                if( luaRuntimeMessage(d_seq->lastError(), QString()) )
                    onErrors();
            }
            stop();
            return;
        }
    }
    if( d_player && d_player->isFinished() && d_player->hasError() )
    {
        if( luaRuntimeMessage(d_player->lastError(), QString()) )
            onErrors();
        stop();
        return;
    }
    const bool ended = d_synth->isLoaded() ? d_renderer->hasEnded() : d_midi->hasEnded();
    if( ended && d_seq->isFinished() )
        stop();
    else
        updateTimeBar();
}

void Ide::onCompile()
{
    ENABLED_IF(d_mode == Idle);
    compile();
}

void Ide::onGenerate()
{
    ENABLED_IF(d_mode == Idle);
    compile(true);
}

void Ide::onPlay()
{
    if( d_mode != Idle && d_paused && !( Gui::UiFunction::me() && Gui::UiFunction::me()->isPreparing() ) )
    {
        setPaused(false);
        return;
    }
    ENABLED_IF( !d_pro->getFiles().isEmpty() && d_mode == Idle );
    start(false);
}

void Ide::onDebug()
{
    ENABLED_IF( !d_pro->getFiles().isEmpty() && d_mode == Idle );
    start(true);
}

void Ide::onStop()
{
    ENABLED_IF( d_mode != Idle );
    stop();
}

void Ide::onExportMidi()
{
    ENABLED_IF( !d_pro->getFiles().isEmpty() && d_mode == Idle );
    if( !compile(true) )
        return;
    const QByteArray piece = currentPiece(true);
    if( piece.isEmpty() )
    {
        logMessage(tr("no piece to play/export"), true);
        return;
    }
    const QString path = QFileDialog::getSaveFileName( this, tr("Export MIDI File"),
                                                       QString::fromUtf8(piece) + ".mid", "MIDI File (*.mid)" );
    if( path.isEmpty() )
        return;
    exportMidi(piece, path);
}

bool Ide::exportMidi(const QByteArray& piece, const QString& path)
{
    if( d_mode != Idle )
    {
        logMessage(tr("cannot export MIDI while playback is active"), true);
        return false;
    }
    if( piece.isEmpty() || d_pro->findModule(piece) == 0 )
    {
        logMessage(tr("no piece to play/export"), true);
        return false;
    }
    SmfWriter smf(d_seq->ppq());
    const QStringList fonts = d_pro->getFonts(true);
    d_soundIndex.load(fonts);
    d_seq->setSoundSettings(&d_soundIndex, &d_pro->sound());
    d_seq->setSynthActive(false);
    d_seq->clearSinks();
    d_seq->addSink(&smf);
    const QString modulePath = QDir(d_pro->getBuildDir(true)).absoluteFilePath(QString::fromUtf8(piece) + ".luabc");
    if( !d_seq->load(modulePath,
                  d_pro->getSeed(), d_pro->getParamMap()) )
    {
        d_seq->clearSinks();
        logMessage(d_seq->lastError(), true);
        return false;
    }
    connect( lua(), SIGNAL(onNotify(int,QByteArray,int)),this,SLOT(onLuaNotify(int,QByteArray,int)) );
    lua()->setPrintToStdout(false);
    quint32 t = 0;
    while( !d_seq->isFinished() )
    {
        t += d_seq->ppq() * 64;
        if( !d_seq->advance(t) )
            break;
    }
    d_seq->clearSinks();
    if( !d_seq->lastError().isEmpty() )
    {
        if( luaRuntimeMessage(d_seq->lastError(), QString()) )
            onErrors();
        logMessage(d_seq->lastError(), true);
        return false;
    }
    if( !smf.save(path) )
    {
        logMessage(tr("cannot write %1").arg(path), true);
        return false;
    }
    logMessage(tr("written %1").arg(path));
    return true;
}

bool Ide::askWavDuration(double& maxMs)
{
    bool ok;
    const int minutes = QInputDialog::getInt(this, tr("Export WAV File"),
                                              tr("The piece does not end. Render for how many minutes?"),
                                              10, 1, 600, 1, &ok);
    if( !ok )
        return false;
    maxMs = minutes * 60000.0;
    return true;
}

bool Ide::prepareWavExport(QByteArray& pieceName, double& maxMs)
{
    if( d_mode != Idle )
    {
        QMessageBox::information(this, tr("WAV Export"), tr("Stop playback before exporting a WAV file."));
        return false;
    }
    if( d_pro->getFiles().isEmpty() || !compile(true) )
        return false;
    pieceName = currentPiece(true);
    if( pieceName.isEmpty() || d_pro->findModule(pieceName) == 0 )
    {
        logMessage(tr("no piece to play/export"), true);
        return false;
    }
    const QStringList fonts = d_pro->getFonts(true);
    QStringList warnings;
    d_soundIndex.load(fonts, &warnings);
    d_seq->setSoundSettings(&d_soundIndex, &d_pro->sound());
    measure(pieceName);
    if( d_interactive )
    {
        QMessageBox::warning(this, tr("WAV Export"),
                             tr("This piece uses live input (MIDIIN or RATE) and cannot be exported."));
        return false;
    }
    maxMs = 0;
    return d_bounded || askWavDuration(maxMs);
}

void Ide::onExportWav()
{
    ENABLED_IF(d_mode == Idle);

    QByteArray pieceName;
    double maxMs = 0;
    if( !prepareWavExport(pieceName, maxMs) )
        return;
    bool gainOk;
    const double gainDb = QInputDialog::getDouble(this, tr("Export WAV File"),
        tr("Master gain (dB):"), d_pro->sound().exportGainDb, -24.0, 12.0, 1, &gainOk);
    if( !gainOk )
        return;
    const float storedGainDb = float(gainDb);
    if( d_pro->sound().exportGainDb != storedGainDb )
    {
        d_pro->sound().exportGainDb = storedGainDb;
        d_pro->touchSound();
    }
    const QString moduleSource = d_pro->findModule(pieceName)->data.value<ModuleData>().source;
    QString projectDir = QFileInfo(moduleSource).absolutePath();
    if( projectDir.isEmpty() )
        projectDir = d_pro->getWorkingDir(true);
    const QString initial = QDir(projectDir).absoluteFilePath(QString::fromUtf8(pieceName) + ".wav");
    const QString path = QFileDialog::getSaveFileName(this, tr("Export WAV File"), initial, tr("WAV Files (*.wav)"));
    if( path.isEmpty() )
        return;
    exportWav(pieceName, path, maxMs, gainDb);
}

bool Ide::exportWav(const QByteArray& pieceName, const QString& path, double maxMs, double gainDb)
{
    if( d_mode != Idle )
    {
        logMessage(tr("cannot export WAV while playback is active"), true);
        return false;
    }
    if( pieceName.isEmpty() || d_pro->findModule(pieceName) == 0 )
    {
        logMessage(tr("no piece to play/export"), true);
        return false;
    }
    const QString piece = QDir(d_pro->getBuildDir(true)).absoluteFilePath(QString::fromUtf8(pieceName) + ".luabc");
    const QStringList fonts = d_pro->getFonts(true);
    measure(pieceName);
    if( d_interactive )
    {
        logMessage(tr("cannot export a piece using live input (MIDIIN or RATE)"), true);
        return false;
    }
    if( !d_bounded && maxMs <= 0 )
    {
        logMessage(tr("a maximum render duration is required for an unbounded piece"), true);
        return false;
    }
    SoundSettings settings = d_pro->sound();
    const bool bounded = d_bounded;
    const double limitMs = bounded ? d_extentMs : maxMs;
    const qint64 limitFrames = qMax(qint64(1), qint64(limitMs * s_rate / 1000.0));
    const int tailFrames = bounded ? ((s_rate * 4 + 1023) / 1024) * 1024 : 0;
    const qint64 progressFrames = bounded ?
        ((qint64(d_extentMs * s_rate / 1000.0) + 1023) / 1024) * 1024 + tailFrames : limitFrames;
    QProgressDialog progress(tr("Rendering WAV file..."), tr("Cancel"), 0, 1000, this);
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(0);
    progress.setValue(0);

    WavWriter wav;
    if( !wav.open(path, s_rate) )
    {
        logMessage(tr("cannot write %1").arg(path), true);
        return false;
    }
    WavRenderResult result;
    const float masterGain = float(pow(10.0, gainDb / 20.0));
    const bool ok = renderOfflineWav(piece, fonts, settings, d_pro->getSeed(),
        d_pro->getParamMap(), bounded, d_extentMs, maxMs, masterGain, &wav,
        &progress, progressFrames, result);
    if( !ok )
    {
        wav.close();
        QFile::remove(path);
        if( result.cancelled )
            logMessage(tr("WAV export cancelled"));
        else
            logMessage(result.error.isEmpty() ? tr("WAV export failed") : result.error, true);
        return false;
    }
    if( !result.warning.isEmpty() )
        logMessage(result.warning, true);
    wav.close();
    progress.setValue(1000);
    const QString peakDb = result.peak > 0.0f ?
        QString::number(20.0f * log10f(result.peak), 'f', 1) : QString("-inf");
    logMessage(tr("exported %1, %2, peak %3 dBFS").arg(path)
               .arg(formatTime(result.frames * 1000.0 / s_rate)).arg(peakDb));
    if( result.peak > 1.0f )
    {
        const double peakDbValue = 20.0 * log10(double(result.peak));
        const double suggestedGain = gainDb - ceil(peakDbValue * 2.0) / 2.0;
        logMessage(tr("clipping; %1 dB would avoid it").arg(suggestedGain, 0, 'f', 1));
    }
    return true;
}

bool Ide::analyzeLevel(const QByteArray& pieceName, double maxMs, double gainDb,
                       float& peak, qint64& peakFrame, double& sumSquares, qint64& frames)
{
    if( d_mode != Idle )
    {
        logMessage(tr("cannot analyze level while playback is active"), true);
        return false;
    }
    if( pieceName.isEmpty() || d_pro->findModule(pieceName) == 0 )
    {
        logMessage(tr("no piece to play/export"), true);
        return false;
    }
    const QString piece = QDir(d_pro->getBuildDir(true)).absoluteFilePath(QString::fromUtf8(pieceName) + ".luabc");
    const QStringList fonts = d_pro->getFonts(true);
    measure(pieceName);
    if( d_interactive )
    {
        logMessage(tr("cannot analyze a piece using live input (MIDIIN or RATE)"), true);
        return false;
    }
    if( !d_bounded && maxMs <= 0 )
    {
        logMessage(tr("a maximum render duration is required for an unbounded piece"), true);
        return false;
    }
    const SoundSettings settings = d_pro->sound();
    const bool bounded = d_bounded;
    const double limitMs = bounded ? d_extentMs : maxMs;
    const qint64 limitFrames = qMax(qint64(1), qint64(limitMs * s_rate / 1000.0));
    const int tailFrames = bounded ? ((s_rate * 4 + 1023) / 1024) * 1024 : 0;
    const qint64 progressFrames = bounded ?
        ((qint64(d_extentMs * s_rate / 1000.0) + 1023) / 1024) * 1024 + tailFrames : limitFrames;
    QProgressDialog progress(tr("Analyzing WAV level..."), tr("Cancel"), 0, 1000, this);
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(0);
    progress.setValue(0);
    WavRenderResult result;
    const float masterGain = float(pow(10.0, gainDb / 20.0));
    const bool ok = renderOfflineWav(piece, fonts, settings, d_pro->getSeed(),
        d_pro->getParamMap(), bounded, d_extentMs, maxMs, masterGain, 0,
        &progress, progressFrames, result);
    if( !ok )
    {
        if( result.cancelled )
            logMessage(tr("WAV level analysis cancelled"));
        else
            logMessage(result.error.isEmpty() ? tr("WAV level analysis failed") : result.error, true);
        return false;
    }
    progress.setValue(1000);
    peak = result.peak;
    peakFrame = result.peakFrame;
    sumSquares = result.sumSquares;
    frames = result.frames;
    return true;
}

void Ide::onAnalyzeLevel()
{
    ENABLED_IF(d_mode == Idle);
    QByteArray piece;
    double maxMs = 0;
    if( !prepareWavExport(piece, maxMs) )
        return;
    const double gainDb = d_pro->sound().exportGainDb;
    float peak = 0;
    qint64 peakFrame = 0;
    double sumSquares = 0;
    qint64 frames = 0;
    if( !analyzeLevel(piece, maxMs, gainDb, peak, peakFrame, sumSquares, frames) )
        return;
    const double peakDbValue = peak > 0.0f ? 20.0 * log10(double(peak)) : -120.0;
    const double rmsValue = frames > 0 ? sumSquares / (2.0 * double(frames)) : 0.0;
    const double rmsDbValue = rmsValue > 0.0 ? 10.0 * log10(rmsValue) : -120.0;
    const double suggestedGain = gainDb + floor((-1.0 - peakDbValue) * 2.0) / 2.0;
    const QString peakDb = peak > 0.0f ? QString::number(peakDbValue, 'f', 1) : QString("-inf");
    const QString rmsDb = rmsValue > 0.0 ? QString::number(rmsDbValue, 'f', 1) : QString("-inf");
    const QString suggested = QString::number(suggestedGain, 'f', 1);
    const QString text = tr("Peak %1 dBFS at %2\nRMS %3 dBFS\nat export gain %4 dB")
        .arg(peakDb).arg(formatTime(double(peakFrame) * 1000.0 / s_rate))
        .arg(rmsDb).arg(gainDb, 0, 'f', 1);
    logMessage(tr("level %1: Peak %2 dBFS at %3, RMS %4 dBFS at export gain %5 dB, use %6 dB")
               .arg(QString::fromUtf8(piece)).arg(peakDb)
               .arg(formatTime(double(peakFrame) * 1000.0 / s_rate)).arg(rmsDb)
               .arg(gainDb, 0, 'f', 1).arg(suggested));
    QMessageBox box(QMessageBox::Information, tr("Analyze Level"), text, QMessageBox::Close, this);
    QPushButton* use = box.addButton(tr("Use %1 dB").arg(suggested), QMessageBox::AcceptRole);
    box.exec();
    if( box.clickedButton() == use && d_pro->sound().exportGainDb != float(suggestedGain) )
    {
        d_pro->sound().exportGainDb = float(suggestedGain);
        d_pro->touchSound();
    }
}

void Ide::onProcessNavigate(const QString& module, int row, bool definition)
{
    Project::File* file = d_pro->findFile(module);
    if( file == 0 )
    {
        const QString base = QFileInfo(module).completeBaseName();
        file = d_pro->findFile(base);
    }
    if( file == 0 )
    {
        logMessage(tr("cannot find source module %1").arg(module), true);
        return;
    }
    showEditor(file->d_filePath, row, 1, false, true);
    Q_UNUSED(definition);
}

void Ide::onNewPro()
{
    ENABLED_IF(d_mode == Idle);
    if( !checkSaved( tr("New Project")) )
        return;
    d_pro->createNew();
    d_tab->onCloseAll();
    syncSound();
    compile();
}

void Ide::onOpenPro()
{
    ENABLED_IF( d_mode == Idle );
    if( !checkSaved( tr("New Project")) )
        return;
    const QString fileName = QFileDialog::getOpenFileName(this, tr("Open Project"),QString(),
                                                          tr("Shannon Project (*.shnpro *.shn)") );
    if (fileName.isEmpty())
        return;
    QDir::setCurrent(QFileInfo(fileName).absolutePath());
    d_tab->onCloseAll();
    d_pro->loadFrom(fileName);
    syncSound();
    compile();
}

void Ide::onSavePro()
{
    ENABLED_IF( d_pro->isDirty() );
    if( !d_pro->getProjectPath().isEmpty() )
        d_pro->save();
    else
        onSaveAs();
}

void Ide::onSaveFile()
{
    Editor* edit = static_cast<Editor*>( d_tab->getCurrentTab() );
    ENABLED_IF( edit && edit->isModified() );
    edit->saveToFile( edit->getPath() );
    Project::File* f = d_pro->findFile( edit->getPath() );
    if( f )
        f->d_cache.clear();
}

void Ide::onSaveAs()
{
    ENABLED_IF(true);
    QString fileName = QFileDialog::getSaveFileName(this, tr("Save Project"),
                                                    QFileInfo(d_pro->getProjectPath()).absolutePath(),
                                                    tr("Shannon Project (*.shnpro *.shn)") );
    if (fileName.isEmpty())
        return;
    QDir::setCurrent(QFileInfo(fileName).absolutePath());
    if( !fileName.endsWith(".shnpro",Qt::CaseInsensitive ) )
        fileName += ".shnpro";
    d_pro->saveTo(fileName);
}

void Ide::onCaption()
{
    const QString star = d_pro->isDirty() ? "*" : "";
    if( d_pro->getProjectPath().isEmpty() )
        setWindowTitle(tr("<unnamed>%2 - %1").arg(qApp->applicationName()).arg(star));
    else
        setWindowTitle(tr("%1%2 - %3").arg(QFileInfo(d_pro->getProjectPath()).fileName()).arg(star)
                       .arg(qApp->applicationName()) );
}

void Ide::onFullScreen()
{
    CHECKED_IF(true,isFullScreen());
    QSettings s;
    if( isFullScreen() )
    {
        showMaximized();
        s.setValue("Fullscreen", false );
    }else
    {
        showFullScreen();
        s.setValue("Fullscreen", true );
    }
}

void Ide::onModsDblClicked(QTreeWidgetItem* item, int)
{
    Project::File* f = item->data(0,Qt::UserRole).value<Project::File*>();
    if( f )
        showEditor( f->d_filePath );
}

void Ide::onModDblClicked(QTreeWidgetItem * item, int)
{
    Declaration* s = item->data(0,Qt::UserRole).value<Declaration*>();
    if( s == 0 )
        return;

    d_curModule = s->getModule();
    d_lock2 = true;
    const QString path = d_tab->getCurrentDoc().toString();
    item->setExpanded(true);
    showEditor( path, s->pos.d_row, s->pos.d_col, false, true );
    d_lock2 = false;
}

void Ide::onStackDblClicked(QTreeWidgetItem* item, int)
{
    if( item == 0 || lua() == 0 )
        return;
    const QString source = item->data(3,Qt::UserRole).toString();
    if( !source.isEmpty() )
        showEditor( source, item->data(2,Qt::UserRole).toInt(), 1 );
    lua()->setActiveLevel(item->data(0,Qt::UserRole).toInt() );
    fillLocals();
}

void Ide::onTabChanged()
{
    const QString path = d_tab->getCurrentDoc().toString();
    onEditorChanged();
    updateTimeBar();
    if( !path.isEmpty() )
    {
        Project::File* f = d_pro->findFile(path);
        if( f )
        {
            fillModule(f->d_mod);
            onCursor();
            return;
        }
    }
    // else
    fillModule(0);
}

void Ide::onTabClosing(int i)
{
    Q_UNUSED(i);
}

void Ide::onEditorChanged()
{
    for( int i = 0; i < d_tab->count(); i++ )
    {
        Editor* e = static_cast<Editor*>( d_tab->widget(i) );
        QFileInfo info( d_tab->getDoc(i).toString() );
        d_tab->setTabText(i, info.fileName() + ( e->isModified() ? "*" : "" ) );
    }
}

void Ide::onErrorsDblClicked()
{
    QTreeWidgetItem* item = d_errs->currentItem();
    if( item )
        showEditor( item->data(0, Qt::UserRole ).toString(),
                    item->data(1, Qt::UserRole ).toInt(), item->data(2, Qt::UserRole ).toInt() );
}

void Ide::onErrors()
{
    d_errs->clear();
    const QList<Project::Error>& errs = d_pro->getErrors();
    for( int i = 0; i < errs.size(); i++ )
    {
        QTreeWidgetItem* item = new QTreeWidgetItem(d_errs);
        item->setText(2, errs[i].msg );
        item->setToolTip(2, item->text(2) );
        Project::File* f = d_pro->findFile(errs[i].path);
        if( f && f->d_mod )
            item->setText(0, f->d_mod->name );
        else
            item->setText(0, QFileInfo(errs[i].path).completeBaseName() );
        item->setToolTip(0, errs[i].path );
        item->setText(1, QString("%1:%2").arg(errs[i].pos.d_row).arg(errs[i].pos.d_col));
        item->setData(0, Qt::UserRole, errs[i].path );
        item->setData(1, Qt::UserRole, errs[i].pos.d_row );
        item->setData(2, Qt::UserRole, errs[i].pos.d_col );
    }
    if( errs.size() )
        d_errs->parentWidget()->show();
    for( int i = 0; i < d_tab->count(); i++ )
        static_cast<Editor*>( d_tab->widget(i) )->updateExtraSelections();
}

void Ide::onOpenFile()
{
    ENABLED_IF( d_mods->currentItem() );
    onModsDblClicked( d_mods->currentItem(), 0 );
}

void Ide::onAddFiles()
{
    ENABLED_IF(true);
    const QStringList files = QFileDialog::getOpenFileNames(this,tr("Add Modules"),QString(),
                                                            "Kanon Module (*.kan)" );
    foreach( const QString& f, files )
    {
        if( !d_pro->addFile(f) )
            qWarning() << "cannot add module" << f;
    }
    compile();
}

void Ide::onNewModule()
{
    ENABLED_IF(true);
    bool ok;
    const QString name = QInputDialog::getText(this, tr("Create Module"), tr("Module Name:"),
                                               QLineEdit::Normal, QString(), &ok ).trimmed();
    if( !ok || name.isEmpty() )
        return;
    if( d_pro->findFile(name) )
    {
        QMessageBox::critical(this,tr("Create Module"), tr("Module name is not unique") );
        return;
    }
    QDir dir( d_pro->getProjectPath().isEmpty() ? QDir::currentPath() :
                                                  QFileInfo(d_pro->getProjectPath()).absolutePath() );
    const QString path = dir.absoluteFilePath(name + ".kan");
    QFile f(path);
    if( f.exists() || !f.open(QIODevice::WriteOnly) )
    {
        QMessageBox::critical(this,tr("Create Module"), tr("Cannot create %1").arg(path) );
        return;
    }
    f.write( QString("MODULE %1;\n\nBEGIN\n  \nEND %1.\n").arg(name).toUtf8() );
    f.close();
    d_pro->addFile(path);
    compile();
    showEditor(path, 4, 3);
}

void Ide::onRemoveFile()
{
    ENABLED_IF( d_mods->currentItem() );
    Project::File* f = d_mods->currentItem()->data(0,Qt::UserRole).value<Project::File*>();
    if( f == 0 )
        return;
    if( QMessageBox::warning( this, tr("Remove Module"),
                              tr("Do you really want to remove module '%1' from project?").arg(f->d_name.constData()),
                           QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Yes ) != QMessageBox::Yes )
        return;
    d_pro->removeFile( f->d_filePath );
    compile();
}

void Ide::onSetMain()
{
    QTreeWidgetItem* item = d_mods->currentItem();
    Project::File* file = item ? item->data(0,Qt::UserRole).value<Project::File*>() : 0;
    CHECKED_IF( file, file && file->d_name == d_pro->getMain() );
    d_pro->setMain( file->d_name == d_pro->getMain() ? QByteArray() : file->d_name );
    fillMods();
}

void Ide::onSetSeed()
{
    ENABLED_IF(true);
    bool ok;
    const int s = QInputDialog::getInt(this, tr("Set Seed"), tr("Random seed:"), d_pro->getSeed(), 0,
                                       2147483645, 1, &ok );
    if( ok )
        d_pro->setSeed(s);
}

void Ide::onSetParams()
{
    ENABLED_IF(true);
    bool ok;
    const QString res = QInputDialog::getMultiLineText(this, tr("Set Parameters"),
                                                       tr("Piece parameters (one key=value per line):"),
                                                       d_pro->getParams().join("\n"), &ok );
    if( ok )
        d_pro->setParams( res.split('\n', QString::SkipEmptyParts) );
}

void Ide::onSounds()
{
    ENABLED_IF( d_mode == Idle );
    QList<Sequencer::SoundRequest> requests = d_seq->soundRequests();
    if( requests.isEmpty() && !compile(true) )
        return;
    const QStringList fonts = d_pro->getFonts(true);
    QStringList warnings;
    d_soundIndex.load(fonts, &warnings);
    requests = d_seq->soundRequests();
    if( requests.isEmpty() )
    {
        const QByteArray main = currentPiece(false);
        if( !main.isEmpty() )
        {
            Sequencer probe;
            probe.setSoundSettings(&d_soundIndex, &d_pro->sound());
            const QString piece = QDir(d_pro->getBuildDir(true)).absoluteFilePath(
                        QString::fromUtf8(main) + ".luabc");
            if( probe.load(piece, d_pro->getSeed(), d_pro->getParamMap()) )
            {
                Sequencer::Extent extent;
                probe.measure(10 * 3600 * 1000.0, 10000, extent);
                requests = probe.soundRequests();
            }
        }
    }
    SoundsDialog dlg(d_pro->sound(), requests, fonts, this);
    if( dlg.exec() != QDialog::Accepted )
        return;
    const SoundSettings result = dlg.result();
    d_pro->sound().fonts = result.fonts;
    d_pro->sound().sounds = result.sounds;
    d_pro->touchSound();
    syncSound();
}

void Ide::onSetMidiPort()
{
    ENABLED_IF( d_mode == Idle );
    QString err;
    QStringList items;
    items << tr("none") << tr("virtual port");
    items << MidiOut::ports(&err);
    bool ok;
    const QString res = QInputDialog::getItem(this, tr("Set MIDI Port"), tr("MIDI output:"), items,
                                              d_pro->getMidiPort() + 2, false, &ok );
    if( ok )
        d_pro->setMidiPort( items.indexOf(res) - 2 );
}

void Ide::onSettings()
{
    ENABLED_IF( d_mode == Idle );
    SoundSettings g = SoundSettings::global();
    SettingsDialog dlg(g, this);
    if( dlg.exec() != QDialog::Accepted )
        return;
    g = dlg.result();
    g.saveGlobal();
    syncMaster();
    if( dlg.applyToProject() )
    {
        const QMap<QString,SoundSettings::Strip> strips = d_pro->sound().strips;
        const QMap<QString,SoundSettings::SoundChoice> sounds = d_pro->sound().sounds;
        const float exportGainDb = d_pro->sound().exportGainDb;
        d_pro->sound() = g;
        d_pro->sound().strips = strips;
        d_pro->sound().sounds = sounds;
        d_pro->sound().exportGainDb = exportGainDb;
        syncSound();
    }
}

void Ide::onMasterSlider(int v)
{
    if( d_mixer )
        d_mixer->setMaster(v / 100.0f);
}

void Ide::onMixerMaster(float g)
{
    if( d_masterSlider && d_masterSlider->value() != int(g * 100) )
    {
        const bool blocked = d_masterSlider->blockSignals(true);
        d_masterSlider->setValue(int(g * 100));
        d_masterSlider->blockSignals(blocked);
    }
    applyMasterGain();
}

void Ide::onMixerChanged()
{
    d_pro->touchSound();
}

void Ide::onMute(bool on)
{
    if( d_masterSlider == 0 )
        return;
    d_isMuted = on;
    d_masterSlider->setEnabled(!on);
    applyMasterGain();
}

void Ide::syncSound()
{
    d_isMuted = false;
    if( d_muteAction )
    {
        const bool blocked = d_muteAction->blockSignals(true);
        d_muteAction->setChecked(false);
        d_muteAction->blockSignals(blocked);
    }
    if( d_masterSlider )
        d_masterSlider->setEnabled(true);
    if( d_mixer )
        d_mixer->refresh();
    applyMasterGain();
}

void Ide::syncMaster()
{
    const float master = SoundSettings::global().master;
    if( d_mixer )
        d_mixer->setMaster(master);
    if( d_masterSlider )
    {
        const bool blocked = d_masterSlider->blockSignals(true);
        d_masterSlider->setValue(int(master * 100));
        d_masterSlider->blockSignals(blocked);
    }
    applyMasterGain();
}

void Ide::applyMasterGain()
{
    const float master = d_isMuted ? 0.0f : SoundSettings::global().master;
    if( d_synth )
        d_synth->setMasterGain(master);
}

int Ide::askRate()
{
    bool ok;
    const int r = QInputDialog::getInt(this, tr("Rating"), tr("RATE() asks for a rating:"), 5, 0, 9, 1, &ok);
    return ok ? r : -1;
}

int Ide::rateHandler(void* data)
{
    Ide* ide = (Ide*)data;
    if( QThread::currentThread() == ide->thread() )
        return ide->askRate();
    int r = -1;
    QMetaObject::invokeMethod(ide, "askRate", Qt::BlockingQueuedConnection, Q_RETURN_ARG(int, r));
    return r;
}

void Ide::onBreak()
{
    ENABLED_IF( d_mode == Debugging && lua() && !lua()->isWaiting() );
    lua()->runToNextLine();
}

bool Ide::luaRuntimeMessage(const QString& msg, const QString& file)
{
    // ["path"]:line: msg or path:line: msg, followed by a traceback
    const QString first = msg.split('\n').first();
    int start = 0;
    QString path;
    if( first.startsWith("[string \"") )
    {
        const int end = first.indexOf("\"]");
        if( end == -1 )
            return false;
        path = first.mid(9, end - 9);
        start = end + 2;
    }else
    {
        const int dot = first.indexOf(".kan:");
        if( dot == -1 )
            return false;
        const int sp = first.lastIndexOf(' ', dot);
        path = first.mid(sp + 1, dot + 4 - sp - 1);
        start = dot + 4;
    }
    if( !QFileInfo(path).isAbsolute() )
    {
        foreach( Project::File* f, d_pro->getFileList() )
            if( QFileInfo(f->d_filePath).fileName() == path )
                path = f->d_filePath;
    }
    if( start >= first.size() || first[start] != ':' )
        return false;
    int colon = first.indexOf(':', start + 1);
    if( colon == -1 )
        colon = first.size();
    const int row = first.mid(start + 1, colon - start - 1).toInt();
    QString text = first.mid(colon + 1).trimmed();
    if( text.isEmpty() )
        text = first;
    d_pro->addError(text, RowCol(row, 1), path.isEmpty() ? file : path );
    return true;
}


static void fillModItems(QTreeWidgetItem* item, Declaration* n, Declaration* p, QHash<Declaration*,QTreeWidgetItem*>& idx , Project* pro);

template<class T>
static void createModItem(T* parent, Declaration* n, QHash<Declaration*,QTreeWidgetItem*>& idx, Project* pro )
{
    if( idx.contains(n) )
    {
        // qWarning() << "fillMod recursion at" << n->getModule()->d_file << n->pos.d_row << n->name;
        return; // can legally happen if record decl contains a typedef using record, as e.g. Meta.Item.ParamCallVal.IP
    }
    switch( n->kind )
    {
    case Declaration::Procedure:
    case Declaration::Process:
        {
            QTreeWidgetItem* item = new QTreeWidgetItem(parent);
            fillModItems(item,n, n, idx, pro);
            item->setToolTip( 0, item->text(0) );
        }
        break;
    }
}

template <class T>
static void walkModItems(T* parent, Declaration* p, QHash<Declaration*,QTreeWidgetItem*>& idx, Project* pro)
{
    typedef QMultiMap<QByteArray,Declaration*> Sort;
    if( p )
    {
        Sort tmp;
        Declaration* n = p->link;
        while( n )
        {
            tmp.insert( n->name.toLower(), n );
            n = n->getNext();
        }
        Sort::const_iterator i;
        for( i = tmp.begin(); i != tmp.end(); ++i )
            createModItem(parent,i.value(),idx, pro);
    }
}

static void fillModItems( QTreeWidgetItem* item, Declaration* n, Declaration* p, QHash<Declaration*,QTreeWidgetItem*>& idx, Project* pro )
{
    const bool pub = n->visi > Declaration::Private;
    item->setText(0,n->name);
    item->setData(0, Qt::UserRole, QVariant::fromValue(n) );
    idx.insert(n,item);
    switch( n->kind )
    {
    case Declaration::Procedure:
        item->setIcon(0, QPixmap( pub ? ":/images/func.png" : ":/images/func_priv.png" ) );
        break;
    case Declaration::Process:
        item->setIcon(0, QPixmap( pub ? ":/images/var.png" : ":/images/var_priv.png" ) );
        break;
    }
    walkModItems(item, p, idx, pro);
}

void Ide::fillModule(Declaration* m)
{
    d_mod->clear();
    d_modIdx.clear();
    d_modTitle->clear();
    if( m == 0 )
        return;
    d_modTitle->setText( QString("'%1'").arg(m->name.constData()) );
    walkModItems(d_mod, m, d_modIdx, d_pro );
}

void Ide::fillMods()
{
    d_mods->clear();
    QMap<QByteArray,Project::File*> sort;
    foreach( Project::File* f, d_pro->getFileList() )
        sort[f->d_name.toLower()] = f;
    foreach( Project::File* f, sort )
    {
        QTreeWidgetItem* item = new QTreeWidgetItem(d_mods);
        item->setText(0, f->d_name);
        item->setToolTip(0,f->d_filePath);
        if( f->d_name == d_pro->getMain() )
        {
            QFont font = item->font(0);
            font.setBold(true);
            item->setFont(0,font);
        }
        if( f->d_mod && f->d_mod->hasErrors )
            item->setForeground(0,Qt::red);
        item->setData(0,Qt::UserRole,QVariant::fromValue(f) );
    }
    foreach( Project::File* f, d_pro->getLibList() )
    {
        QTreeWidgetItem* item = new QTreeWidgetItem(d_mods);
        item->setText(0, f->d_name);
        item->setToolTip(0,tr("%1 (standard library, read only)").arg(f->d_filePath));
        QFont font = item->font(0);
        font.setItalic(true);
        item->setFont(0,font);
        if( f->d_mod && f->d_mod->hasErrors )
            item->setForeground(0,Qt::red);
        item->setData(0,Qt::UserRole,QVariant::fromValue(f) );
    }
}

Ide::Editor* Ide::showEditor(const QString& path, int row, int col, bool setMarker, bool center )
{
    Project::File* f = d_pro->findFile(path);
    if( f == 0 )
        return 0;
    const QString filePath = f->d_filePath;

    const int i = d_tab->findDoc(filePath);
    Editor* edit = 0;
    if( i != -1 )
    {
        d_tab->setCurrentIndex(i);
        edit = static_cast<Editor*>( d_tab->widget(i) );
    }else
    {
        edit = new Editor(this,d_pro);
        createMenu(edit);

        connect(edit, SIGNAL(modificationChanged(bool)), this, SLOT(onEditorChanged()) );
        connect(edit,SIGNAL(sigUpdateLocation(int,int)),this,SLOT(onUpdateLocation(int,int)));
        connect(edit,SIGNAL(cursorPositionChanged()),this,SLOT(onCursor()));

        edit->loadFromFile(filePath);
        edit->setReadOnly(f->d_lib);
        foreach( quint32 l, d_breaks.value(filePath) )
            edit->addBreakPoint(l - 1);

        d_tab->addDoc(edit,filePath);
        onEditorChanged();
    }
    if( row > 0 && col > 0 )
    {
        edit->setCursorPosition( row-1, col-1, center );
        if( setMarker )
            edit->setPositionMarker(row-1);
    }
    edit->updateExtraSelections();
    edit->setFocus();
    return edit;
}

void Ide::showEditor(const Ide::Location& loc)
{
    Editor* e = showEditor( loc.d_file, loc.d_line+1, loc.d_col+1 );
    if( e )
        e->verticalScrollBar()->setValue(loc.d_yoff);
}

void Ide::fillStack()
{
    d_stack->clear();
    Lua::Engine3::StackLevels ls = lua()->getStackTrace();
    bool opened = false;
    for( int level = 0; level < ls.size(); level++ )
    {
        const Lua::Engine3::StackLevel& l = ls[level];
        QTreeWidgetItem* item = new QTreeWidgetItem(d_stack);
        item->setText(0,QString::number(l.d_level));
        item->setData(0,Qt::UserRole,l.d_level);
        item->setText(1,l.d_name);
        if( l.d_inC )
        {
            item->setText(3,"(native)");
            continue;
        }
        const QString source = QString::fromUtf8(l.d_source);
        item->setText(2,QString::number(l.d_line));
        item->setData(2, Qt::UserRole, l.d_line );
        item->setText(3, QFileInfo(source).fileName() );
        item->setData(3, Qt::UserRole, source );
        item->setToolTip(3, source );
        if( !opened && d_pro->findFile(source) )
        {
            showEditor(source, l.d_line, 1, true );
            lua()->setActiveLevel(level);
            opened = true;
        }
    }
    d_stack->parentWidget()->show();
}

void Ide::fillLocals()
{
    d_locals->clear();
    Lua::Engine3::LocalVars vs = lua()->getLocalVars(true, 1);
    foreach( const Lua::Engine3::LocalVar& v, vs )
    {
        if( v.d_name.startsWith('(') )
            continue;
        QTreeWidgetItem* item = new QTreeWidgetItem(d_locals);
        item->setText(0, v.d_isUv ? "^" + v.d_name : v.d_name );
        QString val;
        switch( v.d_type )
        {
        case Lua::Engine3::LocalVar::NIL:
            val = "nil";
            break;
        case Lua::Engine3::LocalVar::FUNC:
            val = "procedure";
            break;
        case Lua::Engine3::LocalVar::TABLE:
            val = "table";
            break;
        case Lua::Engine3::LocalVar::STRING:
            val = "\"" + v.d_value.toString() + "\"";
            break;
        default:
            val = v.d_value.toString();
            break;
        }
        item->setText(1, val);
        item->setToolTip(1, val);
    }
    d_locals->parentWidget()->show();
}

void Ide::removePosMarkers()
{
    for( int i = 0; i < d_tab->count(); i++ )
        static_cast<Editor*>( d_tab->widget(i) )->setPositionMarker(-1);
}

void Ide::enableDbgMenu()
{
    const bool waiting = d_mode == Debugging && lua() && lua()->isWaiting();
    d_dbgBreak->setEnabled( d_mode == Debugging && !waiting );
    d_dbgAbort->setEnabled( d_mode != Idle );
    d_dbgContinue->setEnabled(waiting);
    d_dbgStepIn->setEnabled(waiting);
    d_dbgStepOver->setEnabled(waiting);
    d_dbgStepOut->setEnabled(waiting);
}

void Ide::handleGoBack()
{
    ENABLED_IF( d_backHisto.size() > 1 );
    d_pushBackLock = true;
    d_forwardHisto.push_back( d_backHisto.last() );
    d_backHisto.pop_back();
    showEditor( d_backHisto.last() );
    d_pushBackLock = false;
}

void Ide::handleGoForward()
{
    ENABLED_IF( !d_forwardHisto.isEmpty() );
    Location cur = d_forwardHisto.last();
    d_forwardHisto.pop_back();
    showEditor( cur );
}

void Ide::onUpdateLocation(int line, int col)
{
    Editor* e = static_cast<Editor*>( sender() );
    e->clearBackHisto();
    pushLocation(Location(e->getPath(), line,col,e->verticalScrollBar()->value()));
}

void Ide::onToggleBreakPt()
{
    Editor* edit = static_cast<Editor*>( d_tab->getCurrentTab() );
    ENABLED_IF( edit );
    quint32 line;
    const bool on = edit->toggleBreakPoint(&line);
    const QString path = edit->getPath();
    if( on )
        d_breaks[path].insert(line + 1);
    else
        d_breaks[path].remove(line + 1);
    if( d_mode == Debugging && lua() )
    {
        if( on )
            lua()->addBreak( path.toUtf8(), line + 1 );
        else
            lua()->removeBreak( path.toUtf8(), line + 1 );
    }
}

void Ide::onSingleStep()
{
    ENABLED_IF( d_mode == Debugging && lua()->isWaiting() );
    lua()->runToNextLine();
}

void Ide::onStepOver()
{
    ENABLED_IF( d_mode == Debugging && lua()->isWaiting() );
    lua()->runToNextLine(Lua::Engine3::StepOver);
}

void Ide::onStepOut()
{
    ENABLED_IF( d_mode == Debugging && lua()->isWaiting() );
    lua()->runToNextLine(Lua::Engine3::StepOut);
}

void Ide::onContinue()
{
    ENABLED_IF( d_mode == Debugging && lua()->isWaiting() );
    lua()->runToBreakPoint();
}

void Ide::onLuaNotify(int messageType, QByteArray val1, int)
{
    switch( messageType )
    {
    case Lua::Engine3::Print:
        logMessage(QString::fromUtf8(val1).trimmed());
        break;
    case Lua::Engine3::Error:
        logMessage(QString::fromUtf8(val1).trimmed(), true);
        break;
    case Lua::Engine3::Started:
    case Lua::Engine3::Continued:
    case Lua::Engine3::LineHit:
    case Lua::Engine3::BreakHit:
    case Lua::Engine3::ErrorHit:
    case Lua::Engine3::Finished:
    case Lua::Engine3::Aborted:
        enableDbgMenu();
        break;
    }
}

void Ide::pushLocation(const Ide::Location& loc)
{
    if( d_pushBackLock )
        return;
    if( !d_backHisto.isEmpty() && d_backHisto.last() == loc )
        return;
    d_backHisto.removeAll( loc );
    d_backHisto.push_back( loc );
}

void Ide::onAbout()
{
    ENABLED_IF(true);
    QMessageBox::about( this, qApp->applicationName(),
      tr("<html>Release: %1   Date: %2<br><br>"
      "Welcome to the Shannon IDE<br>and the Kanon algorithmic composition language.<br><br>"
      "See <a href=\"https://github.com/rochus-keller/shannon\">"
         "here</a> for more information.<br><br>"
      "Author: Rochus Keller, me@rochus-keller.ch<br><br>"
      "Licence: <a href=\"https://www.gnu.org/licenses/license-list.html#GNUGPL\">GNU GPL v2 or v3</a>"
      "</html>" ).arg( qApp->applicationVersion() ).arg( QDateTime::currentDateTime().date().toString(Qt::ISODate) ));
}

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    a.setOrganizationName("me@rochus-keller.ch");
    a.setOrganizationDomain("github.com/rochus-keller/shannon");
    a.setApplicationName("Shannon IDE");
    a.setApplicationVersion(SHANNON_VERSION);
    a.setStyle("Fusion");

#ifdef QT_STATIC
    QFontDatabase::addApplicationFont(":/font/DejaVuSansMono.ttf"); // "DejaVu Sans Mono"
    QFontDatabase::addApplicationFont(":/font/NotoSans.ttf"); // "Noto Sans"
    QFont af("Noto Sans");
    a.setFont(af);
#endif

    QString path;
    bool nullAudio = false;
    const QStringList args = QCoreApplication::arguments();
    for( int i = 1; i < args.size(); i++ )
    {
        if( args[i] == "-null" )
            nullAudio = true;
        else if( args[i] == "-rt" && i + 1 < args.size() )
        {
            Sequencer::setRuntimePath(args[i+1]);
            Project::setLibraryPath(args[++i]);
        }
        else if( !args[i].startsWith('-') )
            path = args[i];
    }

    Ide w;
    w.setNullAudio(nullAudio);
    if( !path.isEmpty() )
        w.loadFile(path);

    return a.exec();
}
