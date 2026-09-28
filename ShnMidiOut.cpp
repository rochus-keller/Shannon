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

// plays tick stamped events to a MIDI port by wall clock

#include "ShnMidiOut.h"
#include <string.h>
#include "thirdparty/RtMidi.h"
#include <QElapsedTimer>
using namespace Shn;

MidiOut::MidiOut(EventQueue* q, int ppq, QObject* parent):QThread(parent),d_out(0),d_queue(q),d_ppq(ppq),
    d_stop(false),d_paused(false),d_start(0)
{
    memset(d_pedal, 0, sizeof(d_pedal));
}

MidiOut::~MidiOut()
{
    stop();
    close();
}

QStringList MidiOut::ports(QString* err)
{
    QStringList res;
    try
    {
        RtMidiOut out;
        const unsigned int n = out.getPortCount();
        for( unsigned int i = 0; i < n; i++ )
            res << QString::fromStdString(out.getPortName(i));
    }catch( RtMidiError& e )
    {
        if( err )
            *err = QString::fromStdString(e.getMessage());
    }
    return res;
}

bool MidiOut::open(int port)
{
    close();
    try
    {
        d_out = new RtMidiOut(RtMidi::UNSPECIFIED, "Shannon");
        if( port < 0 )
            d_out->openVirtualPort("Shannon out");
        else
            d_out->openPort(port, "Shannon out");
    }catch( RtMidiError& e )
    {
        d_err = QString::fromStdString(e.getMessage());
        delete d_out;
        d_out = 0;
        return false;
    }
    return true;
}

void MidiOut::close()
{
    if( isRunning() )
        stop();
    delete d_out;
    d_out = 0;
}

void MidiOut::stop()
{
    d_stop = true;
    wait();
}

void MidiOut::send(const Event& e)
{
    if( d_out == 0 )
        return;
    std::vector<unsigned char> msg;
    msg.push_back((unsigned char)(e.type | ( e.chan & 0xf )));
    switch( e.type )
    {
    case Event::NoteOn:
    case Event::NoteOff:
    case Event::Control:
        msg.push_back(e.d1 & 0x7f);
        msg.push_back(e.d2 & 0x7f);
        break;
    case Event::Program:
        msg.push_back(e.d1 & 0x7f);
        break;
    case Event::PitchBend:
        msg.push_back(e.val & 0x7f);
        msg.push_back(( e.val >> 7 ) & 0x7f);
        break;
    default:
        return;
    }
    try
    {
        d_out->sendMessage(&msg);
    }catch( RtMidiError& )
    {
    }
}

void MidiOut::allNotesOff()
{
    for( int ch = 0; ch < 16; ch++ )
    {
        send(Event(Event::Control, 0, ch, 64, 0));
        send(Event(Event::Control, 0, ch, 123, 0));
    }
}

void MidiOut::run()
{
    d_stop = false;
    d_ended.storeRelease(0);
    QElapsedTimer timer;
    timer.start();
    double baseTick = d_start;
    qint64 baseNs = 0;
    double ticksPerNs = double(d_ppq) / 500000000.0;
    bool paused = false;
    while( !d_stop )
    {
        if( d_paused )
        {
            if( !paused )
            {
                baseTick += double(timer.nsecsElapsed() - baseNs) * ticksPerNs;
                allNotesOff();
                paused = true;
            }
            baseNs = timer.nsecsElapsed();
            QThread::msleep(5);
            continue;
        }
        if( paused )
        {
            paused = false;
            for( int ch = 0; ch < 16; ch++ )
                if( d_pedal[ch] )
                    send(Event(Event::Control, 0, ch, 64, d_pedal[ch]));
        }
        const double now = baseTick + double(timer.nsecsElapsed() - baseNs) * ticksPerNs;
        d_now.storeRelease(int(now));
        Event e;
        while( d_queue->peek(e) && double(e.tick) <= now )
        {
            if( e.type == Event::Tempo )
            {
                baseNs += qint64(( double(e.tick) - baseTick ) / ticksPerNs);
                baseTick = e.tick;
                if( e.val > 0 )
                    ticksPerNs = double(d_ppq) / ( double(e.val) * 1000.0 );
            }else if( e.type == Event::End )
            {
                d_ended.storeRelease(1);
                d_stop = true;
            }else
            {
                if( e.type == Event::Control && e.d1 == 64 )
                    d_pedal[e.chan & 0xf] = e.d2;
                send(e);
            }
            d_queue->pop();
        }
        QThread::usleep(500);
    }
    allNotesOff();
}
