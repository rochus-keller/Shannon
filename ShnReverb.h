#ifndef SHNREVERB_H
#define SHNREVERB_H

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

#include <QVector>

namespace Shn
{
    class Reverb
    {
    public:
        Reverb();
        void setSampleRate(int);
        void setRoomSize(float);
        void setDamp(float);
        void setWet(float);
        void setWidth(float);
        float roomSize() const { return d_room; }
        float damp() const { return d_damp; }
        float wet() const { return d_wet; }
        float width() const { return d_width; }
        void process(const float* in, float* out, int frames);
        void mute();
    private:
        struct Comb
        {
            QVector<float> buf;
            int idx;
            float store;
            Comb():idx(0),store(0) {}
        };
        struct Allpass
        {
            QVector<float> buf;
            int idx;
            Allpass():idx(0) {}
        };
        enum { NumCombs = 8, NumAllpasses = 4 };
        Comb d_combL[NumCombs], d_combR[NumCombs];
        Allpass d_apL[NumAllpasses], d_apR[NumAllpasses];
        float d_room, d_damp, d_wet, d_width;
        float d_feedback, d_damp1, d_damp2, d_wet1, d_wet2;
        void update();
    };
}

#endif // SHNREVERB_H
