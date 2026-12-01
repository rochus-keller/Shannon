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

#include "ShnSequencer.h"
#include "ShnSmfWriter.h"
#include "ShnWavWriter.h"
#include "ShnSynth.h"
#include "ShnRenderer.h"
#include "ShnAudioOut.h"
#include "ShnMidiOut.h"
#include "ShnSound.h"
#include "ShnProject.h"
#include "KanLjbcGen.h"
#include "Version.h"
#include <QTemporaryDir>
#include <QDir>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>
#include <math.h>
#include <stdio.h>
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#else
#include <unistd.h>
#endif
using namespace Shn;
using namespace Kan;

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

#define SHANNON_COPYRIGHT   "Shannon %s Algorithmic Composition Runtime\n" \
                            "  (C) 2026 Rochus Keller, available under GPL 2 and 3\n" \
                            "  see github.com/rochus-keller/shannon for more information \n"

static void usage()
{
    fprintf(stderr,
            SHANNON_COPYRIGHT
            "usage: shannon piece.kan|project.shn|project.shnpro [options]\n"
            "  a .kan module is compiled together with the modules of its directory it imports;\n"
            "  a .shn/.shnpro project also supplies the main module, seed, parameters and soundfonts\n"
            "  -o file.mid    write standard MIDI file\n"
            "  -w file.wav    render offline to WAV; -w - writes raw 16 bit stereo PCM to stdout\n"
            "  -m module      override the main module of a project file\n"
            "  -gain dB       master gain for WAV rendering (overrides project export gain)\n"
            "  -sf file       prepend a soundfont to the project fonts; repeatable\n"
            "  -sounds        list fonts and presets, plus piece voice resolution\n"
            "  -play          play live through the integrated synth\n"
            "  -vol v         master volume for live play, 0..127, default 100\n"
            "  -null          use the null audio device (testing)\n"
            "  -midi n        play live to MIDI port n (-1 = virtual port)\n"
            "  -list          list MIDI ports\n"
            "  -from t        start at time t (seconds, m:ss or h:mm:ss)\n"
            "  -length        print the duration of the piece (open-ended pieces: at least 10 hours)\n"
            "  -seed n        random seed 0..2147483645 (default 1)\n"
            "  -p key=value   piece parameter, repeatable\n"
            "  -rate n        sample rate (default 44100)\n"
            "  -rt dir        load Shannon.lua and the library modules from dir instead of the built-in runtime\n",
            SHANNON_VERSION);
}

static double parseTime(const QString& str)
{
    // seconds, m:ss or h:mm:ss; returns ms or -1
    const QStringList parts = str.split(':');
    double res = 0;
    for( int i = 0; i < parts.size(); i++ )
    {
        bool ok;
        const double v = parts[i].toDouble(&ok);
        if( !ok || v < 0 || parts.size() > 3 )
            return -1;
        res = res * 60.0 + v;
    }
    return res * 1000.0;
}

static QString formatTime(double ms)
{
    const qint64 s = qint64(ms / 1000.0 + 0.5);
    if( s >= 3600 )
        return QString("%1:%2:%3").arg(s / 3600).arg(s / 60 % 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0'));
    return QString("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QChar('0'));
}

static bool skipTo(Sequencer& seq, double ms)
{
    if( ms <= 0 )
        return true;
    if( !seq.skipTo(ms) )
    {
        fprintf(stderr, "%s\n", seq.lastError().toUtf8().constData());
        return false;
    }
    fprintf(stderr, "starting at %s, tick %u\n", formatTime(ms).toUtf8().constData(), seq.lastTick());
    return true;
}

static void printErrors(const Project& pro)
{
    foreach( const Project::Error& e, pro.getErrors() )
        fprintf(stderr, "%s:%d:%d: %s\n", e.path.toUtf8().constData(), int(e.pos.d_row), int(e.pos.d_col),
                e.msg.toUtf8().constData());
}

static bool compileSource(Project& pro, const QString& path, const QString& mainMod, const QString& outDir, QString& piece)
{
    // translates the source module or the main module of the project to outDir and returns its luabc path
    const QFileInfo info(path);
    QByteArray main;
    bool ok;
    if( info.suffix() == "shnpro" || info.suffix() == "shn" )
    {
        if( !pro.loadFrom(info.absoluteFilePath()) )
        {
            fprintf(stderr, "cannot load project %s\n", path.toUtf8().constData());
            return false;
        }
        ok = pro.parse();
        if( ok && !mainMod.isEmpty() )
        {
            const QByteArray name = mainMod.toUtf8();
            if( pro.findModule(name) )
                pro.setMain(name);
            else
            {
                fprintf(stderr, "cannot find module '%s' in project\n", name.constData());
                return false;
            }
        }
        main = pro.getMain();
        if( main.isEmpty() && !pro.getDependencyOrder().isEmpty() )
            main = pro.getDependencyOrder().last()->name;
    }else
    {
        if( !mainMod.isEmpty() )
        {
            fprintf(stderr, "a main module can only be set for project files\n");
            return false;
        }
        if( !info.isFile() )
        {
            fprintf(stderr, "cannot open %s\n", path.toUtf8().constData());
            return false;
        }
        pro.initializeFromDir(info.absoluteDir());
        main = info.completeBaseName().toUtf8();
        ok = pro.parse(main);
    }
    if( !ok )
    {
        printErrors(pro);
        return false;
    }
    foreach( Declaration* m, pro.getDependencyOrder() )
    {
        QFile out( QDir(outDir).absoluteFilePath(QString::fromUtf8(m->name) + ".luabc") );
        if( !out.open(QIODevice::WriteOnly) )
        {
            fprintf(stderr, "cannot write %s\n", out.fileName().toUtf8().constData());
            return false;
        }
        LjbcGen gen;
        if( !gen.translate(m, &out) )
        {
            foreach( const LjbcGen::Error& e, gen.getErrors() )
                fprintf(stderr, "%s:%d:%d: %s\n", e.path.toUtf8().constData(), int(e.pos.d_row), int(e.pos.d_col),
                        e.msg.toUtf8().constData());
            return false;
        }
    }
    if( main.isEmpty() )
    {
        fprintf(stderr, "no main module\n");
        return false;
    }
    piece = QDir(outDir).absoluteFilePath(QString::fromUtf8(main) + ".luabc");
    return true;
}

static int stdinRate(void*)
{
    fprintf(stderr, "rate: ");
    fflush(stderr);
    char buf[32];
    if( fgets(buf, sizeof(buf), stdin) == 0 )
        return -1;
    return atoi(buf);
}

static void printSounds(const SoundIndex& index, const Sequencer* seq)
{
    for( int i = 0; i < index.count(); i++ )
    {
        const SoundFontInfo* font = index.font(i);
        if( font == 0 )
            continue;
        printf("font %d\t%s%s\n", i, font->name.toUtf8().constData(),
               i == 0 ? "\t(embedded default)" : "");
        for( int j = 0; j < font->presets.size(); j++ )
        {
            const SoundPreset& p = font->presets[j];
            printf("preset\t%d\t%d\t%d\t%s\n", i, p.bank, p.program, p.name.toUtf8().constData());
        }
    }
    if( seq )
    {
        const QList<Sequencer::SoundRequest> requests = seq->soundRequests();
        printf("voice\trequested\tchannel\tfont\tsound\thow\n");
        for( int i = 0; i < requests.size(); i++ )
        {
            const Sequencer::SoundRequest& r = requests[i];
            printf("%s\t%s\t%d\t%s\t%s\t%s\n", r.voice.toUtf8().constData(),
                   r.requested.toUtf8().constData(), r.channel, r.font.toUtf8().constData(),
                   r.sound.toUtf8().constData(), r.how.toUtf8().constData());
        }
    }
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    QString piece, smfPath, wavPath, mainMod;
    bool play = false, nullDev = false, list = false;
    int midiPort = -2, rate = 44100;
    QStringList cliFonts;
    bool showSounds = false;
    double gainDb = 0;
    double fromMs = 0;
    double volume = 100.0 / 127.0; // 0..1
    bool gainSet = false;
    bool length = false;
    quint32 seed = 1;
    bool seedSet = false;
    bool version = false;
    QMap<QByteArray,QByteArray> params;
    const QStringList args = app.arguments();
    for( int i = 1; i < args.size(); i++ )
    {
        const QString a = args[i];
        const bool more = i + 1 < args.size();
        if( a == "-o" && more )
            smfPath = args[++i];
        else if( a == "-w" && more )
            wavPath = args[++i];
        else if( a == "-m" && more )
            mainMod = args[++i];
        else if( a == "-gain" && more )
        {
            bool ok = false;
            gainDb = args[++i].toDouble(&ok);
            if( !ok || !qIsFinite(gainDb) )
            {
                fprintf(stderr, "invalid gain %s\n", args[i].toUtf8().constData());
                return 1;
            }
            gainSet = true;
        }
        else if( a == "-vol" && more )
        {
            bool ok = false;
            volume = double(args[++i].toUInt(&ok));
            if( !ok || volume > 127.0 )
            {
                fprintf(stderr, "invalid volume %s\n", args[i].toUtf8().constData());
                return 1;
            }else
                volume = volume / 127.0;
        }
        else if( a == "-sf" && more )
            cliFonts.append(args[++i]);
        else if( a == "-sounds" )
            showSounds = true;
        else if( a == "-play" )
            play = true;
        else if( a == "-null" )
            nullDev = true;
        else if( a == "-list" )
            list = true;
        else if( a == "-midi" && more )
            midiPort = args[++i].toInt();
        else if( a == "-from" && more )
        {
            fromMs = parseTime(args[++i]);
            if( fromMs < 0 )
            {
                fprintf(stderr, "invalid time %s\n", args[i].toUtf8().constData());
                return 1;
            }
        }
        else if( a == "-length" )
            length = true;
        else if( a == "-seed" && more )
        {
            bool ok = false;
            const QString seedArg = args[++i];
            const uint value = seedArg.toUInt(&ok);
            if( !ok || value > 2147483645u )
            {
                fprintf(stderr, "seed must be an integer from 0 to 2147483645\n");
                return 1;
            }
            seed = value;
            seedSet = true;
        }
        else if( a == "-rate" && more )
            rate = args[++i].toInt();
        else if( a == "-rt" && more )
        {
            Sequencer::setRuntimePath(args[i + 1]);
            Project::setLibraryPath(args[++i]);
        }
        else if( a == "-p" && more )
        {
            const QByteArray kv = args[++i].toUtf8();
            const int eq = kv.indexOf('=');
            if( eq > 0 )
                params[kv.left(eq)] = kv.mid(eq + 1);
        }else if( !a.startsWith('-') && piece.isEmpty() )
            piece = a;
        else if( a == "-v" || a == "-version" )
            version = true;
        else
        {
            usage();
            return 1;
        }
    }

    if( version )
    {
        fprintf(stdout, SHANNON_COPYRIGHT, SHANNON_VERSION);
        fflush(stdout);
        if( piece.isEmpty() )
            return 1;
    }

    int pcmFd = -1;
    if( wavPath == "-" )
    {
        fflush(stdout);
        int redirectResult;
#ifdef _WIN32
        pcmFd = _dup(1);
        redirectResult = _dup2(2, 1);
        if( pcmFd >= 0 )
            _setmode(pcmFd, _O_BINARY);
#else
        pcmFd = dup(1);
        redirectResult = dup2(2, 1);
#endif
        if( pcmFd < 0 || redirectResult < 0 )
        {
            fprintf(stderr, "cannot redirect stdout for PCM\n");
            return 1;
        }
    }

    if( list )
    {
        QString err;
        const QStringList ports = MidiOut::ports(&err);
        if( !err.isEmpty() )
            fprintf(stderr, "%s\n", err.toUtf8().constData());
        for( int i = 0; i < ports.size(); i++ )
            printf("%d: %s\n", i, ports[i].toUtf8().constData());
        if( piece.isEmpty() )
            return 0;
    }
    if( piece.isEmpty() && showSounds )
    {
        QStringList paths;
        for( int i = 0; i < cliFonts.size(); i++ )
            paths.append(QFileInfo(cliFonts[i]).absoluteFilePath());
        SoundIndex index;
        QStringList warnings;
        if( !index.load(paths, &warnings) )
            return 1;
        printSounds(index, 0);
        return 0;
    }
    if( piece.isEmpty() )
    {
        usage();
        return 1;
    }
    QTemporaryDir genDir;
    Project pro;
    const QString suffix = QFileInfo(piece).suffix();
    const bool projectInput = ( suffix == "shnpro" || suffix == "shn" );
    if( suffix == "kan" || suffix == "shnpro" || suffix == "shn" )
    {
        if( !genDir.isValid() )
        {
            fprintf(stderr, "cannot create a temporary directory\n");
            return 1;
        }
        if( !compileSource(pro, piece, mainMod, genDir.path(), piece) )
            return 1;
        if( suffix == "shnpro" || suffix == "shn" )
        {
            if( !seedSet )
                seed = pro.getSeed();
            QMap<QByteArray,QByteArray> pp = pro.getParamMap();
            QMap<QByteArray,QByteArray>::const_iterator j;
            for( j = params.begin(); j != params.end(); ++j )
                pp[j.key()] = j.value();
            params = pp;
        }
    }
    QStringList fontPaths;
    for( int i = 0; i < cliFonts.size(); i++ )
        fontPaths.append(QFileInfo(cliFonts[i]).absoluteFilePath());
    if( projectInput )
        fontPaths += pro.getFonts(true);
    SoundSettings settings = projectInput ? pro.sound() : SoundSettings();
    SoundIndex soundIndex;
    QStringList fontWarnings;
    if( !soundIndex.load(fontPaths, &fontWarnings) )
    {
        fprintf(stderr, "cannot load embedded default soundfont\n");
        return 1;
    }
    foreach( const QString& warning, fontWarnings )
        fprintf(stderr, "%s\n", warning.toUtf8().constData());
    const bool live = play || midiPort != -2;
    if( live && !wavPath.isEmpty() )
    {
        fprintf(stderr, "-w cannot be combined with live output\n");
        return 1;
    }

    SynthSet synths;
    if( live || !wavPath.isEmpty() )
    {
        QStringList loadWarnings;
        if( !synths.load(fontPaths, rate, &loadWarnings) )
        {
            fprintf(stderr, "cannot load embedded default soundfont\n");
            return 1;
        }
        foreach( const QString& warning, loadWarnings )
            fprintf(stderr, "%s\n", warning.toUtf8().constData());
    }

    Sequencer seq;
    seq.setSoundSettings(&soundIndex, &settings);
    seq.setSynthActive(!showSounds && (play || !wavPath.isEmpty()));
    if( !seq.load(piece, seed, params) )
    {
        fprintf(stderr, "%s\n", seq.lastError().toUtf8().constData());
        return 1;
    }
    if( showSounds )
    {
        Sequencer::Extent extent;
        if( !seq.measure(10 * 3600 * 1000.0, 10000, extent) )
        {
            fprintf(stderr, "%s\n", seq.lastError().toUtf8().constData());
            return 1;
        }
        printSounds(soundIndex, &seq);
        return 0;
    }
    seq.setRateHandler(stdinRate, 0);
    if( length )
    {
        Sequencer::Extent x;
        const bool ok = seq.measure(10 * 3600 * 1000.0, 10000, x);
        if( !ok )
        {
            fprintf(stderr, "%s\n", seq.lastError().toUtf8().constData());
            return 1;
        }
        printf("length %s%s, %u ticks%s\n", x.bounded ? "" : ">= ", formatTime(x.ms).toUtf8().constData(),
               x.ticks, x.interactive ? ", uses live input" : "");
        return ok ? 0 : 1;
    }
    SmfWriter smf(seq.ppq());
    if( !smfPath.isEmpty() )
        seq.addSink(&smf);

    QElapsedTimer timer;
    timer.start();
    int res = 0;
    if( !live )
    {
        if( wavPath.isEmpty() )
        {
            if( !skipTo(seq, fromMs) )
                return 1;
            smf.setOrigin(seq.lastTick());
            quint32 t = seq.lastTick();
            while( !seq.isFinished() )
            {
                t += seq.ppq() * 64;
                if( !seq.advance(t) )
                    break;
            }
        }else
        {
            const double selectedGainDb = gainSet ? gainDb :
                (projectInput ? pro.sound().exportGainDb : 0.0);
            const float masterGain = float(pow(10.0, selectedGainDb / 20.0));
            if( projectInput )
                settings.applyReverbTo(&synths);
            synths.setMasterGain(masterGain);
            EventQueue q;
            seq.addSink(&q);
            if( !skipTo(seq, fromMs) )
                return 1;
            smf.setOrigin(seq.lastTick());
            WavWriter wav;
            const bool opened = wavPath == "-" ? wav.openRaw(pcmFd, rate) : wav.open(wavPath, rate);
            if( !opened )
            {
                fprintf(stderr, "cannot write %s\n", wavPath.toUtf8().constData());
                return 1;
            }
            OfflineRenderResult rendered;
            if( !renderOfflineWav(&seq, &synths, settings, &q, seq.lastTick(), rate,
                                  true, 0, 0, true, &wav, 0, 0, rendered) )
            {
                wav.close();
                fprintf(stderr, "%s\n", rendered.error.toUtf8().constData());
                return 1;
            }
            const qint64 framesWritten = rendered.frames;
            wav.close();
            const QString peakDb = wav.peak() > 0.0f ?
                QString::number(20.0 * log10(double(wav.peak())), 'f', 1) : QString("-inf");
            const QByteArray output = wavPath == "-" ?
                QByteArray("pcm stdout") : QByteArray("wav ") + wavPath.toUtf8();
            fprintf(stderr, "%s, %s, peak %s dBFS\n", output.constData(),
                    formatTime(framesWritten * 1000.0 / rate).toUtf8().constData(), peakDb.toUtf8().constData());
            if( wav.peak() > 1.0f )
            {
                const double peakDbValue = 20.0 * log10(double(wav.peak()));
                const double suggestedGain = selectedGainDb - ceil(peakDbValue * 2.0) / 2.0;
                fprintf(stderr, "clipping; %.1f dB would avoid it\n", suggestedGain);
            }
        }
        if( !seq.lastError().isEmpty() )
        {
            fprintf(stderr, "%s\n", seq.lastError().toUtf8().constData());
            res = 1;
        }
    }else
    {
        EventQueue audioQ, midiQ;
        synths.setMasterGain(volume);
        Renderer r(&synths, &audioQ, seq.ppq());
        AudioOut audio;
        MidiOut midi(&midiQ, seq.ppq());
        Clock* clock = 0;
        RendererClock rc(&r);
        MidiClock mc(&midi);
        if( play )
        {
            seq.addSink(&audioQ);
            clock = &rc;
        }
        if( midiPort != -2 )
        {
            if( !midi.open(midiPort) )
            {
                fprintf(stderr, "%s\n", midi.lastError().toUtf8().constData());
                return 1;
            }
            seq.addSink(&midiQ);
            if( clock == 0 )
                clock = &mc;
        }
        Player player(&seq, clock);
        if( !skipTo(seq, fromMs) )
            return 1;
        smf.setOrigin(seq.lastTick());
        r.setStartTick(seq.lastTick());
        midi.setStartTick(seq.lastTick());
        seq.advance(seq.lastTick() + 1); // prime the queues before the clocks start
        applyStrips(settings, seq, &synths);
        int appliedSoundRequests = seq.soundRequests().size();
        if( projectInput )
            settings.applyReverbTo(&synths);
        player.start();
        if( play && !audio.open(&r, rate, 256, nullDev) )
        {
            player.stop();
            fprintf(stderr, "%s\n", audio.lastError().toUtf8().constData());
            return 1;
        }
        if( midiPort != -2 )
            midi.start();
        if( play )
            fprintf(stderr, "playing on %s\n", audio.deviceName().toUtf8().constData());

        while( !( play ? r.hasEnded() : midi.hasEnded() ) && !player.hasError() )
        {
            QThread::msleep(50);
            const int soundRequestCount = seq.soundRequests().size();
            if( soundRequestCount != appliedSoundRequests )
            {
                applyStrips(settings, seq, &synths);
                appliedSoundRequests = soundRequestCount;
            }
        }
        if( play )
            QThread::msleep(3000);

        player.stop();
        if( player.hasError() )
        {
            fprintf(stderr, "%s\n", player.lastError().toUtf8().constData());
            res = 1;
        }
        if( play )
        {
            const int late = audio.takeLateBlocks();
            if( late > 0 )
            {
#ifdef _DEBUG
                fprintf(stderr, "audio: %d blocks rendered too late (Debug build)\n", late);
#else
                fprintf(stderr, "audio: %d blocks rendered too late\n", late);
#endif
            }
        }
        midi.close();
        audio.close();
    }
    if( !smfPath.isEmpty() )
    {
        if( !smf.save(smfPath) )
        {
            fprintf(stderr, "cannot write %s\n", smfPath.toUtf8().constData());
            res = 1;
        }else
            fprintf(stderr, "smf %s events %d\n", smfPath.toUtf8().constData(), smf.count());
    }
    fprintf(stderr, "end tick %u, %lld ms\n", seq.lastTick(), timer.elapsed());
    return res;
}
