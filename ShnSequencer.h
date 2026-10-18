#ifndef KANSEQUENCER_H
#define KANSEQUENCER_H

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

#include <QObject>
#include <QList>
#include <QMap>
#include <QStringList>
#include <QThread>
#include <QMutex>
#include <QPair>

namespace Lua
{
    class Engine3;
}

namespace Shn
{
    class EventSink;
    class Event;
    class SoundIndex;
    struct SoundSettings;

    class Sequencer
    {
    public:
        struct SoundRequest
        {
            QString voice, requested, font, sound, how;
            int fontIndex, channel;
            SoundRequest():fontIndex(0),channel(-1) {}
        };

        Sequencer();
        ~Sequencer();
        bool init(quint32 seed, const QMap<QByteArray,QByteArray>& params);
        bool begin(const QString& pieceFile);
        Lua::Engine3* getEngine() const { return d_lua; }
        bool load(const QString& pieceFile, quint32 seed, const QMap<QByteArray,QByteArray>& params);
        bool advance(quint32 untilTick);
        bool skipTo(double ms); 
        struct Extent
        {
            quint32 ticks;
            double ms;
            bool bounded; 
            bool interactive; 
            Extent():ticks(0),ms(0),bounded(false),interactive(false) {}
        };
        bool measure(double maxMs, int cpuMs, Extent&); 
        double msAt(quint32 tick) const; 
        quint32 tickAt(double ms) const;
        bool isFinished() const { return d_finished; }
        quint32 lastTick() const { return d_lastTick; }
        quint32 usPerQuarter() const { return d_usPerQuarter; }
        int ppq() const { return 480; }
        void addSink(EventSink* s) { d_sinks.append(s); }
        void clearSinks() { d_sinks.clear(); }
        QString lastError() const { return d_err; }
        static void setRuntimePath(const QString& dir) { s_runtimeDir = dir; }
        static void emitEvent(int type, int tick, int chan, int d1, int d2, int val);
        void setSoundSettings(const SoundIndex* index, const SoundSettings* settings)
            { d_soundIndex = index; d_soundSettings = settings; }
        void setSynthActive(bool active) { d_synthActive = active; }
        QString voiceName(int port, int chan) const;
        void setVoiceName(int font, int chan, const QByteArray& name, const QByteArray& requested,
                          const QByteArray& sound, const QByteArray& how);
        QList<SoundRequest> soundRequests() const;
        int resolveSound(const QByteArray& voice, const QByteArray& requested, int gm,
                         int* bank, int* program, char* how, int howSize,
                         char* sound, int soundSize);
        typedef int (*RateHandler)(void*);
        void setRateHandler(RateHandler h, void* data) { d_rate = h; d_rateData = data; }
        bool isMuted() const { return d_muted; }
        int askRate() const { return d_rate ? d_rate(d_rateData) : -1; }
    private:
        QMutex d_lock;
        QMap<int,QByteArray> d_voiceNames;
        const SoundIndex* d_soundIndex;
        const SoundSettings* d_soundSettings;
        QList<SoundRequest> d_soundRequests;
        QStringList d_warnedVoices;
        QList< QPair<quint32,quint32> > d_tempi; // tick, us per quarter
        RateHandler d_rate;
        void* d_rateData;
        void put(const Event&);
        bool usesInput();
        bool loadRuntime(QByteArray& code);
        Lua::Engine3* d_lua;
        QList<EventSink*> d_sinks;
        QString d_err;
        quint32 d_lastTick, d_usPerQuarter;
        bool d_finished;
        bool d_muted; 
        bool d_synthActive;
        bool d_trace;
        QStringList d_traceWatch;
        static QString s_runtimeDir; // default: built in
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
