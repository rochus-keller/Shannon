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

// per channel rendering using TinySoundFont
// mixer and reverb setters may be called from any thread

#define STB_VORBIS_HEADER_ONLY
#include "thirdparty/stb_vorbis.c"
#undef STB_VORBIS_HEADER_ONLY
#define STB_VORBIS_INCLUDE_STB_VORBIS_H
#define TSF_IMPLEMENTATION
#include "thirdparty/tsf.h"
#include "ShnSynth.h"
#include <QFile>
using namespace Shn;

static const float s_defaultSend = 40.0f / 127.0f; // GM default for CC91

Synth::Synth():d_tsf(0),d_rate(44100),d_master(1.0f),d_quiet(true)
{
    for( int i = 0; i < Channels; i++ )
    {
        d_gain[i] = 1.0f;
        d_pan[i] = 0.0f;
        d_sendTrim[i] = 1.0f;
        d_ccSend[i] = s_defaultSend;
        d_level[i] = 0.0f;
        d_mute[i] = false;
        d_bank[i] = 0;
        d_soft[i] = false;
    }
    d_chanBuf.fill(0, Channels * MaxBlock * 2);
    d_sendBuf.fill(0, MaxBlock * 2);
}

Synth::~Synth()
{
    if( d_tsf )
        tsf_close(d_tsf);
}

bool Synth::load(const QString& path, int rate)
{
    if( d_tsf )
        tsf_close(d_tsf);
    d_tsf = tsf_load_filename(path.toLocal8Bit().constData());
    if( d_tsf == 0 )
    {
        d_quiet = true;
        return false;
    }
    d_rate = rate;
    tsf_set_output(d_tsf, TSF_STEREO_INTERLEAVED, rate, 0.0f);
    tsf_set_max_voices(d_tsf, 256);
    d_reverb.setSampleRate(rate);
    reset();
    return true;
}

bool Synth::loadMemory(const QByteArray& data, int rate)
{
    if( d_tsf )
        tsf_close(d_tsf);
    d_tsf = tsf_load_memory(data.constData(), data.size());
    if( d_tsf == 0 )
    {
        d_quiet = true;
        return false;
    }
    d_rate = rate;
    tsf_set_output(d_tsf, TSF_STEREO_INTERLEAVED, rate, 0.0f);
    tsf_set_max_voices(d_tsf, 256);
    d_reverb.setSampleRate(rate);
    reset();
    return true;
}

void Synth::reset()
{
    d_quiet = true;
    if( d_tsf == 0 )
        return;
    tsf_reset(d_tsf);
    for( int ch = 0; ch < Channels; ch++ )
    {
        tsf_channel_set_presetnumber(d_tsf, ch, 0, ch == 9);
        d_ccSend[ch] = s_defaultSend;
        d_bank[ch] = 0;
        d_soft[ch] = false;
    }
    d_reverb.mute();
}

void Synth::allSoundOff()
{
    if( d_tsf == 0 )
        return;
    for( int ch = 0; ch < Channels; ch++ )
        tsf_channel_sounds_off_all(d_tsf, ch);
}

void Synth::freeVoices(int ch, int key)
{
    // a struck key damps its previous sound, as on a piano; when all voices are taken, the oldest
    // one is released so that tsf can reuse it
    struct tsf_voice* v = d_tsf->voices;
    struct tsf_voice* vEnd = v + d_tsf->voiceNum;
    struct tsf_voice* oldest = 0;
    int free = 0;
    for( ; v != vEnd; v++ )
    {
        if( v->playingPreset == -1 )
            free++;
        else if( v->playingChannel == ch && v->playingKey == key )
        {
            if( v->ampenv.segment < TSF_SEGMENT_RELEASE )
                tsf_voice_endquick(d_tsf, v);
        }else if( v->ampenv.segment < TSF_SEGMENT_RELEASE && ( oldest == 0 || v->playIndex < oldest->playIndex ) )
            oldest = v;
    }
    if( free < 4 && oldest )
    {
        const unsigned int idx = oldest->playIndex;
        for( v = d_tsf->voices; v != vEnd; v++ )
            if( v->playingPreset != -1 && v->playIndex == idx && v->ampenv.segment < TSF_SEGMENT_RELEASE )
                tsf_voice_endquick(d_tsf, v);
    }
}

void Synth::dispatch(const Event& e)
{
    if( d_tsf == 0 )
        return;
    const int ch = e.chan & 0xf;
    switch( e.type )
    {
    case Event::NoteOn:
        if( e.d2 == 0 )
            tsf_channel_note_off(d_tsf, ch, e.d1);
        else
        {
            d_quiet = false;
            freeVoices(ch, e.d1);
            const float vel = d_soft[ch] ? e.d2 * 0.75f : e.d2;
            tsf_channel_note_on(d_tsf, ch, e.d1, vel / 127.0f);
        }
        break;
    case Event::NoteOff:
        tsf_channel_note_off(d_tsf, ch, e.d1);
        break;
    case Event::Control:
        if( e.d1 == 91 )
            d_ccSend[ch] = e.d2 / 127.0f;
        else
        {
            if( e.d1 == 0 )
                d_bank[ch] = e.d2;
            if( e.d1 == 67 )
                d_soft[ch] = e.d2 >= 64;
            else if( e.d1 == 121 )
                d_soft[ch] = false;
            tsf_channel_midi_control(d_tsf, ch, e.d1, e.d2);
        }
        break;
    case Event::Program:
        if( !tsf_channel_set_bank_preset(d_tsf, ch, ch == 9 ? 128 : d_bank[ch], e.d1) &&
            !tsf_channel_set_presetnumber(d_tsf, ch, e.d1, ch == 9) )
            tsf_channel_set_presetindex(d_tsf, ch, 0);
        break;
    case Event::PitchBend:
        tsf_channel_set_pitchwheel(d_tsf, ch, e.val);
        break;
    }
}

void Synth::render(float* out, int frames)
{
    // stereo interleaved, overwrites out
    while( frames > 0 )
    {
        const int n = frames < MaxBlock ? frames : MaxBlock;
        renderBlock(out, n);
        out += 2 * n;
        frames -= n;
    }
}

void Synth::renderBlock(float* out, int frames)
{
    const int len = frames * 2;
    if( d_quiet || d_tsf == 0 )
    {
        d_quiet = true;
        memset(out, 0, len * sizeof(float));
        return;
    }
    memset(out, 0, len * sizeof(float));
    float* cb = d_chanBuf.data();
    float* sb = d_sendBuf.data();
    memset(cb, 0, Channels * MaxBlock * 2 * sizeof(float));
    memset(sb, 0, len * sizeof(float));
    bool active[Channels];
    for( int ch = 0; ch < Channels; ch++ )
        active[ch] = false;

    bool hasVoice = false;
    struct tsf_voice* v = d_tsf->voices;
    struct tsf_voice* vEnd = v + d_tsf->voiceNum;
    for( ; v != vEnd; v++ )
    {
        if( v->playingPreset == -1 )
            continue;
        hasVoice = true;
        const int ch = v->playingChannel & 0xf;
        active[ch] = true;
        tsf_voice_render(d_tsf, v, cb + ch * MaxBlock * 2, frames);
    }

    for( int ch = 0; ch < Channels; ch++ )
    {
        if( !active[ch] || d_mute[ch] )
            continue;
        const float* in = cb + ch * MaxBlock * 2;
        const float g = d_gain[ch] * d_master;
        const float p = d_pan[ch];
        const float gl = g * ( p > 0.0f ? 1.0f - p : 1.0f );
        const float gr = g * ( p < 0.0f ? 1.0f + p : 1.0f );
        const float s = d_ccSend[ch] * d_sendTrim[ch] * d_master;
        float peak = d_level[ch];
        for( int i = 0; i < frames; i++ )
        {
            const float l = in[2*i] * gl;
            const float r = in[2*i+1] * gr;
            out[2*i] += l;
            out[2*i+1] += r;
            sb[2*i] += l * s;
            sb[2*i+1] += r * s;
            const float a = ( l < 0 ? -l : l ) > ( r < 0 ? -r : r ) ? ( l < 0 ? -l : l ) : ( r < 0 ? -r : r );
            if( a > peak )
                peak = a;
        }
        d_level[ch] = peak;
    }
    d_reverb.process(sb, out, frames);
    if( !hasVoice )
    {
        float peak = 0.0f;
        for( int i = 0; i < len; i++ )
        {
            const float a = out[i] < 0.0f ? -out[i] : out[i];
            if( a > peak )
                peak = a;
        }
        if( peak < 1.0e-5f )
            d_quiet = true;
    }
}

float Synth::channelLevel(int ch)
{
    const float l = d_level[ch & 0xf];
    d_level[ch & 0xf] = 0.0f;
    return l;
}

QString Synth::presetName(int ch) const
{
    if( d_tsf == 0 )
        return QString();
    const int idx = tsf_channel_get_preset_index(d_tsf, ch);
    const char* name = tsf_get_presetname(d_tsf, idx);
    return name ? QString::fromLatin1(name) : QString();
}

SynthSet::SynthSet():d_master(1.0f)
{
    d_synths.append(&d_default);
    d_buffer.fill(0.0f, Synth::MaxBlock * 2);
}

SynthSet::~SynthSet()
{
    clear();
}

void SynthSet::clear()
{
    for( int i = 1; i < d_synths.size(); i++ )
        delete d_synths[i];
    d_synths.clear();
    d_synths.append(&d_default);
    d_default.allSoundOff();
}

bool SynthSet::load(const QStringList& fonts, int rate, QStringList* warnings)
{
    clear();
    QFile builtin(":/sounds/Velocity_Grand_Piano.sf3"); // tiny default sound
    if( !builtin.open(QIODevice::ReadOnly) || !d_default.loadMemory(builtin.readAll(), rate) )
        return false;
    d_default.setMasterGain(d_master);
    for( int i = 0; i < fonts.size(); i++ )
    {
        Synth* y = new Synth;
        if( !y->load(fonts[i], rate) )
        {
            delete y;
            if( warnings )
                warnings->append(QString("cannot load soundfont %1").arg(fonts[i]));
            continue;
        }
        y->setMasterGain(d_master);
        d_synths.append(y);
    }
    return true;
}

Synth* SynthSet::synth(int font) const
{
    return font >= 0 && font < d_synths.size() ? d_synths[font] : 0;
}

void SynthSet::dispatch(const Event& e)
{
    Synth* y = synth(e.chan >> 4);
    if( y )
    {
        Event local = e;
        local.chan &= 15;
        y->dispatch(local);
    }
}

void SynthSet::render(float* out, int frames)
{
    while( frames > 0 )
    {
        const int n = frames < Synth::MaxBlock ? frames : Synth::MaxBlock;
        memset(out, 0, n * 2 * sizeof(float));
        for( int i = 0; i < d_synths.size(); i++ )
        {
            if( d_synths[i]->isQuiet() )
                continue;
            float* b = d_buffer.data();
            d_synths[i]->render(b, n);
            for( int j = 0; j < n * 2; j++ )
                out[j] += b[j];
        }
        out += n * 2;
        frames -= n;
    }
}

void SynthSet::allSoundOff()
{
    for( int i = 0; i < d_synths.size(); i++ )
        d_synths[i]->allSoundOff();
}

void SynthSet::reset()
{
    for( int i = 0; i < d_synths.size(); i++ )
        d_synths[i]->reset();
}

void SynthSet::setMasterGain(float gain)
{
    d_master = gain;
    for( int i = 0; i < d_synths.size(); i++ )
        d_synths[i]->setMasterGain(gain);
}

float SynthSet::channelLevel(int font, int channel)
{
    Synth* y = synth(font);
    return y ? y->channelLevel(channel) : 0.0f;
}

Reverb& SynthSet::reverb(int font)
{
    return synth(font)->reverb();
}
