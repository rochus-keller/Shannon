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

#ifndef KANEVENT_H
#define KANEVENT_H

#include <QtGlobal>

namespace Shn
{
    struct Event
    {
        enum Type { NoteOff = 0x80, NoteOn = 0x90, Control = 0xb0, Program = 0xc0,
                    PitchBend = 0xe0, Tempo = 0x100, End = 0x101 };
        quint32 tick;
        quint32 val; // Tempo: microseconds per quarter, PitchBend: 0..16383
        quint16 type;
        quint16 chan;
        quint8 d1, d2;
        Event():tick(0),val(0),type(0),chan(0),d1(0),d2(0) {}
        Event(quint16 t, quint32 tick, quint16 c, quint8 a, quint8 b, quint32 v = 0):
            tick(tick),val(v),type(t),chan(c),d1(a),d2(b) {}
    };

    class EventSink
    {
    public:
        virtual ~EventSink() {}
        virtual void put(const Event&) = 0;
    };
}

#endif // KANEVENT_H
