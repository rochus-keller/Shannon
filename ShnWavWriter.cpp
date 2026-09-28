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

// write to 16 bit PCM stereo


#include "ShnWavWriter.h"
#include <QtEndian>
#include <QVarLengthArray>
using namespace Shn;

WavWriter::WavWriter():d_frames(0),d_peak(0),d_raw(false)
{
}

WavWriter::~WavWriter()
{
    close();
}

static void put32(char* p, quint32 v)
{
    qToLittleEndian<quint32>(v, (uchar*)p);
}

static void put16(char* p, quint16 v)
{
    qToLittleEndian<quint16>(v, (uchar*)p);
}

bool WavWriter::open(const QString& path, int rate)
{
    close();
    d_raw = false;
    d_file.setFileName(path);
    if( !d_file.open(QIODevice::WriteOnly) )
        return false;
    char h[44];
    memcpy(h, "RIFF", 4);
    put32(h + 4, 36);
    memcpy(h + 8, "WAVEfmt ", 8);
    put32(h + 16, 16);
    put16(h + 20, 1);
    put16(h + 22, 2);
    put32(h + 24, rate);
    put32(h + 28, rate * 4);
    put16(h + 32, 4);
    put16(h + 34, 16);
    memcpy(h + 36, "data", 4);
    put32(h + 40, 0);
    d_file.write(h, 44);
    d_frames = 0;
    d_peak = 0;
    return true;
}

bool WavWriter::openRaw(int fd, int sampleRate)
{
    Q_UNUSED(sampleRate);
    close();
    if( !d_file.open(fd, QIODevice::WriteOnly, QFileDevice::AutoCloseHandle) )
        return false;
    d_raw = true;
    d_frames = 0;
    d_peak = 0;
    return true;
}

void WavWriter::write(const float* in, int frames)
{
    if( !d_file.isOpen() )
        return;
    QVarLengthArray<char, 4096> buf(frames * 4);
    for( int i = 0; i < frames * 2; i++ )
    {
        float v = in[i];
        const float a = v < 0 ? -v : v;
        if( a > d_peak )
            d_peak = a;
        if( v > 1.0f )
            v = 1.0f;
        else if( v < -1.0f )
            v = -1.0f;
        put16(buf.data() + 2 * i, quint16(qint16(v * 32767.0f)));
    }
    d_file.write(buf.constData(), frames * 4);
    d_frames += frames;
}

void WavWriter::close()
{
    if( !d_file.isOpen() )
    {
        d_raw = false;
        return;
    }
    if( d_raw )
    {
        d_file.flush();
        d_file.close();
        d_raw = false;
        return;
    }
    char b[4];
    d_file.seek(4);
    put32(b, 36 + d_frames * 4);
    d_file.write(b, 4);
    d_file.seek(40);
    put32(b, d_frames * 4);
    d_file.write(b, 4);
    d_file.close();
    d_raw = false;
}
