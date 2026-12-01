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

// simple reverb effect based on Freeverb, wet output only

#include "ShnReverb.h"
#include <math.h>
using namespace Shn;

static const int s_combTuning[] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
static const int s_allpassTuning[] = { 556, 441, 341, 225 };
static const int s_stereoSpread = 23;
static const float s_fixedGain = 0.015f;
static const float s_scaleWet = 3.0f;
static const float s_scaleDamp = 0.4f;
static const float s_scaleRoom = 0.28f;
static const float s_offsetRoom = 0.7f;
static const float s_allpassFeedback = 0.5f;

static inline float undenormal(float v)
{
    return ( v > -1e-20f && v < 1e-20f ) ? 0.0f : v;
}

Reverb::Reverb():d_room(0.5f),d_damp(0.5f),d_wet(1.0f / s_scaleWet),d_width(1.0f)
{
    setSampleRate(44100);
}

void Reverb::setSampleRate(int rate)
{
    const double f = double(rate) / 44100.0;
    for( int i = 0; i < NumCombs; i++ )
    {
        d_combL[i].buf.fill(0, int(s_combTuning[i] * f + 0.5));
        d_combR[i].buf.fill(0, int((s_combTuning[i] + s_stereoSpread) * f + 0.5));
        d_combL[i].idx = d_combR[i].idx = 0;
    }
    for( int i = 0; i < NumAllpasses; i++ )
    {
        d_apL[i].buf.fill(0, int(s_allpassTuning[i] * f + 0.5));
        d_apR[i].buf.fill(0, int((s_allpassTuning[i] + s_stereoSpread) * f + 0.5));
        d_apL[i].idx = d_apR[i].idx = 0;
    }
    update();
}

void Reverb::setRoomSize(float v)
{
    d_room = v;
    update();
}

void Reverb::setDamp(float v)
{
    d_damp = v;
    update();
}

void Reverb::setWet(float v)
{
    d_wet = v;
    update();
}

void Reverb::setWidth(float v)
{
    d_width = v;
    update();
}

void Reverb::mute()
{
    for( int i = 0; i < NumCombs; i++ )
    {
        d_combL[i].buf.fill(0);
        d_combR[i].buf.fill(0);
        d_combL[i].store = d_combR[i].store = 0;
    }
    for( int i = 0; i < NumAllpasses; i++ )
    {
        d_apL[i].buf.fill(0);
        d_apR[i].buf.fill(0);
    }
}

void Reverb::update()
{
    const float wet = d_wet * s_scaleWet;
    d_wet1 = wet * ( d_width / 2.0f + 0.5f );
    d_wet2 = wet * ( ( 1.0f - d_width ) / 2.0f );
    d_feedback = d_room * s_scaleRoom + s_offsetRoom;
    d_damp1 = d_damp * s_scaleDamp;
    d_damp2 = 1.0f - d_damp1;
}

static inline float comb(QVector<float>& buf, int& idx, float& store, float in,
                         float feedback, float damp1, float damp2)
{
    float* b = buf.data();
    const float out = b[idx];
    store = undenormal( out * damp2 + store * damp1 );
    b[idx] = in + store * feedback;
    if( ++idx >= buf.size() )
        idx = 0;
    return out;
}

static inline float allpass(QVector<float>& buf, int& idx, float in)
{
    float* b = buf.data();
    const float bufout = b[idx];
    b[idx] = undenormal( in + bufout * s_allpassFeedback );
    if( ++idx >= buf.size() )
        idx = 0;
    return bufout - in;
}

void Reverb::process(const float* in, float* out, int frames)
{
    // stereo interleaved, adds to out
    for( int n = 0; n < frames; n++ )
    {
        const float input = ( in[2*n] + in[2*n+1] ) * s_fixedGain;
        float l = 0, r = 0;
        for( int i = 0; i < NumCombs; i++ )
        {
            l += comb(d_combL[i].buf, d_combL[i].idx, d_combL[i].store, input, d_feedback, d_damp1, d_damp2);
            r += comb(d_combR[i].buf, d_combR[i].idx, d_combR[i].store, input, d_feedback, d_damp1, d_damp2);
        }
        for( int i = 0; i < NumAllpasses; i++ )
        {
            l = allpass(d_apL[i].buf, d_apL[i].idx, l);
            r = allpass(d_apR[i].buf, d_apR[i].idx, r);
        }
        out[2*n] += l * d_wet1 + r * d_wet2;
        out[2*n+1] += r * d_wet1 + l * d_wet2;
    }
}
