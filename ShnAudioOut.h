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

#ifndef SHNAUDIOOUT_H
#define SHNAUDIOOUT_H

#include <QString>

namespace Shn
{
    class Renderer;

    class AudioOut
    {
    public:
        AudioOut();
        ~AudioOut();
        bool open(Renderer*, int sampleRate, int periodFrames = 256, bool nullDevice = false);
        void close();
        bool isOpen() const;
        int takeLateBlocks();
        QString lastError() const { return d_err; }
        QString deviceName() const;
    private:
        struct Imp;
        Imp* d_imp;
        QString d_err;
    };
}

#endif // SHNAUDIOOUT_H
