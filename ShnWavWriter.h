#ifndef SHNWAVWRITER_H
#define SHNWAVWRITER_H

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

#include <QFile>

namespace Shn
{
    class WavWriter
    {
    public:
        WavWriter();
        ~WavWriter();
        bool open(const QString& path, int sampleRate);
        bool openRaw(int fd, int sampleRate);
        void write(const float* interleaved, int frames);
        void close();
        float peak() const { return d_peak; }
    private:
        QFile d_file;
        quint32 d_frames;
        float d_peak;
        bool d_raw;
    };
}

#endif // SHNWAVWRITER_H
