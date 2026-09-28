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

#ifndef SHNMIDIOUT_H
#define SHNMIDIOUT_H

#include "ShnEventQueue.h"
#include <QThread>
#include <QStringList>

namespace rt
{
    namespace midi
    {
        class RtMidiOut;
    }
}

namespace Shn
{
    class MidiOut : public QThread
    {
    public:
        explicit MidiOut(EventQueue*, int ppq = 480, QObject* parent = 0);
        ~MidiOut();
        static QStringList ports(QString* err = 0);
        bool open(int port);
        void close();
        void stop();
        void setStartTick(quint32 t) { d_start = t; d_now.storeRelease(int(t)); } // before start
        void setPaused(bool on) { d_paused = on; } // all notes off; the clock stops
        bool isPaused() const { return d_paused; }
        bool hasEnded() const { return d_ended.loadAcquire() != 0; }
        quint32 currentTick() const { return quint32(d_now.loadAcquire()); }
        QString lastError() const { return d_err; }
    protected:
        void run();
    private:
        void send(const Event&);
        void allNotesOff();
        rt::midi::RtMidiOut* d_out;
        EventQueue* d_queue;
        int d_ppq;
        volatile bool d_stop;
        volatile bool d_paused;
        quint32 d_start;
        quint8 d_pedal[16];
        QAtomicInt d_now, d_ended;
        QString d_err;
    };
}

#endif // SHNMIDIOUT_H
