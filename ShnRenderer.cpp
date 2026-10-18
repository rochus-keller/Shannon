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

// the renderer consumes events and renders the synth sample accurate
// the clock starts at tick 0

#include "ShnRenderer.h"
#include "ShnSynth.h"
#include "ShnSequencer.h"
#include "ShnSound.h"
#include "ShnWavWriter.h"
#include <string.h>
using namespace Shn;

static void addLevels(const float* buf, int frames, qint64 offset, OfflineRenderResult& result)
{
    for( int i = 0; i < frames * 2; i++ )
    {
        const float a = buf[i] < 0.0f ? -buf[i] : buf[i];
        result.sumSquares += double(buf[i]) * double(buf[i]);
        if( a > result.peak )
        {
            result.peak = a;
            result.peakFrame = offset + i / 2;
        }
    }
}

bool Shn::renderOfflineWav(Sequencer* seq, SynthSet* synths, const SoundSettings& settings,
                           EventQueue* queue, quint32 startTick, int sampleRate, bool runToEnd,
                           qint64 maxFrames, qint64 progressFrames, bool renderTail,
                           WavWriter* writer, OfflineProgress progress, void* progressData,
                           OfflineRenderResult& result)
{
    result = OfflineRenderResult();
    Renderer renderer(synths, queue, seq->ppq());
    renderer.setStartTick(startTick);
    applyStrips(settings, *seq, synths);
    qint64 nextProgress = sampleRate / 2;
    float buf[1024 * 2];
    bool failed = false;
    while( runToEnd ? !renderer.hasEnded() : result.frames < maxFrames )
    {
        if( !seq->isFinished() && !seq->advance(renderer.currentTick() + seq->ppq()) )
        {
            failed = true;
            result.error = seq->lastError();
            break;
        }
        applyStrips(settings, *seq, synths);
        int frames = 1024;
        if( !runToEnd && result.frames + frames > maxFrames )
            frames = int(maxFrames - result.frames);
        renderer.render(buf, frames);
        addLevels(buf, frames, result.frames, result);
        if( writer )
            writer->write(buf, frames);
        result.frames += frames;
        if( progress && result.frames >= nextProgress )
        {
            if( !progress(progressData, result.frames, progressFrames) )
            {
                result.cancelled = true;
                break;
            }
            nextProgress += sampleRate / 2;
        }
    }
    if( renderTail && renderer.hasEnded() && !failed && !result.cancelled )
    {
        const int tailFrames = ((sampleRate * 4 + 1023) / 1024) * 1024;
        for( int n = 0; n < tailFrames; n += 1024 )
        {
            synths->render(buf, 1024);
            addLevels(buf, 1024, result.frames, result);
            if( writer )
                writer->write(buf, 1024);
            result.frames += 1024;
            if( progress && result.frames >= nextProgress )
            {
                if( !progress(progressData, result.frames, progressFrames) )
                {
                    result.cancelled = true;
                    break;
                }
                nextProgress += sampleRate / 2;
            }
        }
    }
    return !failed && !result.cancelled;
}

Renderer::Renderer(SynthSet* s, EventQueue* q, int ppq):d_synths(s),d_queue(q),d_ppq(ppq),d_paused(false)
{
    reset();
}

void Renderer::reset()
{
    d_tick = 0;
    d_ticksPerSample = double(d_ppq) * 2.0 / double(d_synths->synth(0)->sampleRate());
    d_now.storeRelease(0);
    d_ended.storeRelease(0);
}

void Renderer::setStartTick(quint32 t)
{
    // to be called before rendering starts
    d_tick = t;
    d_now.storeRelease(int(t));
}

double Renderer::ticksPerSecond() const
{
    return d_ticksPerSample * d_synths->synth(0)->sampleRate();
}

void Renderer::dispatch(const Event& e)
{
    if( e.type == Event::Tempo )
    {
        if( e.val > 0 )
            d_ticksPerSample = double(d_ppq) * 1000000.0 / ( double(e.val) * d_synths->synth(0)->sampleRate() );
    }else if( e.type == Event::End )
        d_ended.storeRelease(1);
    else
        d_synths->dispatch(e);
}

void Renderer::render(float* out, int frames)
{
    // stereo interleaved
    if( d_paused )
    {
        memset(out, 0, frames * 2 * sizeof(float));
        return;
    }
    while( frames > 0 )
    {
        int n = frames;
        Event e;
        if( d_queue->peek(e) )
        {
            const double dt = double(e.tick) - d_tick;
            if( dt <= 0.0 )
            {
                dispatch(e);
                d_queue->pop();
                continue;
            }
            const double ns = dt / d_ticksPerSample;
            if( ns < double(n) )
            {
                n = int(ns);
                if( double(n) < ns )
                    n++;
            }
        }
        d_synths->render(out, n);
        out += 2 * n;
        frames -= n;
        d_tick += n * d_ticksPerSample;
    }
    d_now.storeRelease(int(d_tick));
}
