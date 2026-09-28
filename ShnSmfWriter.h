#ifndef SHNSMFWRITER_H
#define SHNSMFWRITER_H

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

#include <QList>
#include <QByteArray>
#include <QString>
#include "ShnEvent.h"

namespace Shn
{
    class SmfWriter : public EventSink
    {
    public:
        explicit SmfWriter(int ppq = 480);
        void put(const Event&);
        void setOrigin(quint32 t);
        void setTrackName(int chan, const QByteArray&);
        void clear();
        QByteArray toBytes() const;
        bool save(const QString& path) const;
        int count() const { return d_events.size(); }
    private:
        QList<Event> d_events;
        QByteArray d_names[16];
        int d_ppq;
        quint32 d_origin;
    };
}

#endif // SHNSMFWRITER_H
