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

#include "ShnAudioOut.h"
#include "ShnMidiOut.h"
#include "ShnProject.h"
#include "ShnSequencer.h"
#include "KanLjbcGen.h"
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


#define SHANNON_COPYRIGHT   "Shannon %s Algorithmic Composition Runtime\n" \
                            "  (C) 2026 Rochus Keller, available under GPL 2 and 3\n" \
                            "  see github.com/rochus-keller/shannon for more information \n"



static void printErrors(const Project& pro)
{
    foreach( const Project::Error& e, pro.getErrors() )
        fprintf(stderr, "%s:%d:%d: %s\n", e.path.toUtf8().constData(), int(e.pos.d_row), int(e.pos.d_col),
                e.msg.toUtf8().constData());
}

static bool compileSource(Project& pro, const QString& path, const QString& outDir, QString& piece)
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
        main = pro.getMain();
        if( main.isEmpty() && !pro.getDependencyOrder().isEmpty() )
            main = pro.getDependencyOrder().last()->name;
    }else
    {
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


int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    QString piece;
    bool play = false, nullDev = false, list = false;
    int midiPort = -2, rate = 44100;
    QStringList cliFonts;
    double gainDb = 0;
    bool gainSet = false;
    quint32 seed = 1;
    bool seedSet = false;
    bool version = false;
    QMap<QByteArray,QByteArray> params;
    const QStringList args = app.arguments();
    for( int i = 1; i < args.size(); i++ )
    {
        const QString a = args[i];
        const bool more = i + 1 < args.size();
        if( a == "-gain" && more )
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
        else if( a == "-sf" && more )
            cliFonts.append(args[++i]);
        else if( a == "-play" )
            play = true;
        else if( a == "-null" )
            nullDev = true;
        else if( a == "-list" )
            list = true;
        else if( a == "-midi" && more )
            midiPort = args[++i].toInt();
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
            return 1;
        }
    }

    if( version )
    {
        fprintf(stdout, SHANNON_COPYRIGHT, "0.1");
        fflush(stdout);
        if( piece.isEmpty() )
            return 1;
    }

    int pcmFd = -1;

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
    if( piece.isEmpty() )
    {
        fprintf(stderr, "expecting Kanon file\n");
        return 1;
    }
    QTemporaryDir genDir;
    Project pro;
    const QString suffix = QFileInfo(piece).suffix();
    const bool projectInput = ( suffix == "shnpro" );
    if( suffix == "kan" || suffix == "shnpro" )
    {
        if( !genDir.isValid() )
        {
            fprintf(stderr, "cannot create a temporary directory\n");
            return 1;
        }
        if( !compileSource(pro, piece, genDir.path(), piece) )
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
    QStringList fontWarnings;
    foreach( const QString& warning, fontWarnings )
        fprintf(stderr, "%s\n", warning.toUtf8().constData());
    const bool live = play || midiPort != -2;

    Sequencer seq;
    if( !seq.load(piece, seed, params) )
    {
        fprintf(stderr, "%s\n", seq.lastError().toUtf8().constData());
        return 1;
    }

    QElapsedTimer timer;
    timer.start();
    int res = 0;
    if( !live )
    {
        if( !seq.lastError().isEmpty() )
        {
            fprintf(stderr, "%s\n", seq.lastError().toUtf8().constData());
            res = 1;
        }
    }else
    {
        Clock* clock = 0;
        Renderer* r = 0;
        EventQueue midiQ;
        AudioOut audio;
        MidiOut midi(&midiQ, seq.ppq());
        Player player(&seq, clock);
        midi.setStartTick(seq.lastTick());
        seq.advance(seq.lastTick() + 1); // prime the queues before the clocks start
        player.start();
        if( play && !audio.open(r, rate, 256, nullDev) )
        {
            player.stop();
            fprintf(stderr, "%s\n", audio.lastError().toUtf8().constData());
            return 1;
        }
        if( midiPort != -2 )
            midi.start();
        if( play )
            fprintf(stderr, "playing on %s\n", audio.deviceName().toUtf8().constData());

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
    fprintf(stderr, "end tick %u, %lld ms\n", seq.lastTick(), timer.elapsed());
    return res;
}
