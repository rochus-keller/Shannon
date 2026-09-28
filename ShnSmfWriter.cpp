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

// writes tandard MIDI file type 1, track 0 for tempo, then one track per used channel
// expects events in tick order

#include "ShnSmfWriter.h"
#include <QFile>
using namespace Shn;

static void writeVlq(QByteArray& out, quint32 v)
{
    char buf[5];
    int n = 0;
    buf[n++] = v & 0x7f;
    while( v >>= 7 )
        buf[n++] = 0x80 | ( v & 0x7f );
    while( n > 0 )
        out.append(buf[--n]);
}

static void write32(QByteArray& out, quint32 v)
{
    out.append(char(v >> 24));
    out.append(char(v >> 16));
    out.append(char(v >> 8));
    out.append(char(v));
}

static void write16(QByteArray& out, quint16 v)
{
    out.append(char(v >> 8));
    out.append(char(v));
}

static void appendTrack(QByteArray& file, const QByteArray& data)
{
    file.append("MTrk");
    write32(file, data.size() + 4);
    file.append(data);
    file.append(char(0x00)); // end of track
    file.append(char(0xff));
    file.append(char(0x2f));
    file.append(char(0x00));
}

SmfWriter::SmfWriter(int ppq):d_ppq(ppq),d_origin(0)
{
}

void SmfWriter::put(const Event& e)
{
    if( e.type == Event::End )
        return;
    Event f = e;
    f.tick = e.tick > d_origin ? e.tick - d_origin : 0;
    d_events.append(f);
}

void SmfWriter::setOrigin(quint32 t)
{
    // tick t becomes 0, earlier events are moved to 0
    for( int i = 0; i < d_events.size(); i++ )
        d_events[i].tick = d_events[i].tick > t ? d_events[i].tick - t : 0;
    d_origin = t;
}

void SmfWriter::setTrackName(int chan, const QByteArray& name)
{
    if( chan >= 0 && chan < 16 )
        d_names[chan] = name;
}

void SmfWriter::clear()
{
    d_events.clear();
}

QByteArray SmfWriter::toBytes() const
{
    bool used[16];
    for( int i = 0; i < 16; i++ )
        used[i] = !d_names[i].isEmpty();
    for( int i = 0; i < d_events.size(); i++ )
        if( d_events[i].type != Event::Tempo )
            used[d_events[i].chan & 0xf] = true;
    int ntracks = 1;
    for( int i = 0; i < 16; i++ )
        if( used[i] )
            ntracks++;

    QByteArray file;
    file.append("MThd");
    write32(file, 6);
    write16(file, 1);
    write16(file, ntracks);
    write16(file, d_ppq);

    QByteArray t;
    quint32 last = 0;
    for( int i = 0; i < d_events.size(); i++ )
    {
        const Event& e = d_events[i];
        if( e.type != Event::Tempo )
            continue;
        writeVlq(t, e.tick - last);
        last = e.tick;
        t.append(char(0xff));
        t.append(char(0x51));
        t.append(char(0x03));
        t.append(char(e.val >> 16));
        t.append(char(e.val >> 8));
        t.append(char(e.val));
    }
    appendTrack(file, t);

    for( int ch = 0; ch < 16; ch++ )
    {
        if( !used[ch] )
            continue;
        t.clear();
        last = 0;
        if( !d_names[ch].isEmpty() )
        {
            t.append(char(0x00));
            t.append(char(0xff));
            t.append(char(0x03));
            writeVlq(t, d_names[ch].size());
            t.append(d_names[ch]);
        }
        for( int i = 0; i < d_events.size(); i++ )
        {
            const Event& e = d_events[i];
            if( e.type == Event::Tempo || ( e.chan & 0xf ) != ch )
                continue;
            writeVlq(t, e.tick - last);
            last = e.tick;
            t.append(char(e.type | ch));
            switch( e.type )
            {
            case Event::NoteOn:
            case Event::NoteOff:
            case Event::Control:
                t.append(char(e.d1 & 0x7f));
                t.append(char(e.d2 & 0x7f));
                break;
            case Event::Program:
                t.append(char(e.d1 & 0x7f));
                break;
            case Event::PitchBend:
                t.append(char(e.val & 0x7f));
                t.append(char(( e.val >> 7 ) & 0x7f));
                break;
            }
        }
        appendTrack(file, t);
    }
    return file;
}

bool SmfWriter::save(const QString& path) const
{
    QFile f(path);
    if( !f.open(QIODevice::WriteOnly) )
        return false;
    f.write(toBytes());
    return true;
}
