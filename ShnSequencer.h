/*
* Copyright 2026 Rochus Keller <mailto:me@rochus-keller.ch>
*
*  This file is part of the Kanon algorithmic composition language project.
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

#ifndef KANSEQUENCER_H
#define KANSEQUENCER_H

#include <QObject>
#include <QList>
#include <QMap>
#include <QThread>

namespace Lua
{
    class Engine2;
}

namespace Shn
{
    class EventSink;
    class Event;

    class Sequencer
    {
    public:
        Sequencer();
        ~Sequencer();
        bool init(quint32 seed, const QMap<QByteArray,QByteArray>& params);
        bool begin(const QString& pieceFile);
        Lua::Engine2* getEngine() const { return d_lua; }
        bool load(const QString& pieceFile, quint32 seed, const QMap<QByteArray,QByteArray>& params);
        bool advance(quint32 untilTick); // generates all events with tick < untilTick
        bool isFinished() const { return d_finished; }
        quint32 lastTick() const { return d_lastTick; }
        quint32 usPerQuarter() const { return d_usPerQuarter; }
        int ppq() const { return 480; }
        void addSink(EventSink* s) { d_sinks.append(s); }
        void clearSinks() { d_sinks.clear(); }
        QString lastError() const { return d_err; }
        static void setRuntimePath(const QString& dir) { s_runtimeDir = dir; } // default: built in
        static void emitEvent(int type, int tick, int chan, int d1, int d2, int val);
    private:
        void put(const Event&);
        bool loadRuntime(QByteArray& code);
        Lua::Engine2* d_lua;
        QList<EventSink*> d_sinks;
        QString d_err;
        quint32 d_lastTick, d_usPerQuarter;
        bool d_finished;
        static QString s_runtimeDir;
    };

    class Clock
    {
    public:
        virtual ~Clock() {}
        virtual quint32 currentTick() const = 0;
    };

    class Player : public QThread
    {
    public:
        Player(Sequencer*, Clock*, int lookaheadMs = 250, QObject* parent = 0);
        void stop();
        bool hasError() const { return !d_err.isEmpty(); }
        QString lastError() const { return d_err; }
    protected:
        void run();
    private:
        Sequencer* d_seq;
        Clock* d_clock;
        int d_lookahead;
        volatile bool d_stop;
        QString d_err;
    };
}

#endif // KANSEQUENCER_H
