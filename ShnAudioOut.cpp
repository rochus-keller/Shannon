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

#include "ShnAudioOut.h"
#include "ShnRenderer.h"
#include "thirdparty/miniaudio.h"
#include <QAtomicInt>
#include <QElapsedTimer>
using namespace Shn;

struct AudioOut::Imp
{
    ma_context ctx;
    ma_device dev;
    bool ctxOk, devOk;
    Renderer* renderer;
    QAtomicInt lateBlocks;
    Imp():ctxOk(false),devOk(false),renderer(0),lateBlocks(0) {}
    static void callback(ma_device* dev, void* out, const void*, ma_uint32 frames)
    {
        Imp* imp = (Imp*)dev->pUserData;
        QElapsedTimer timer;
        timer.start();
        imp->renderer->render((float*)out, frames);
        const qint64 budget = qint64(frames) * 1000000000 / dev->sampleRate;
        if( timer.nsecsElapsed() > budget )
            imp->lateBlocks.fetchAndAddOrdered(1);
    }
};

AudioOut::AudioOut():d_imp(new Imp())
{
}

AudioOut::~AudioOut()
{
    close();
    delete d_imp;
}

bool AudioOut::open(Renderer* r, int rate, int period, bool nullDevice)
{
    close();
    d_imp->renderer = r;
    d_imp->lateBlocks.fetchAndStoreOrdered(0);
    ma_result res;
    if( nullDevice )
    {
        ma_backend backends[1] = { ma_backend_null };
        res = ma_context_init(backends, 1, NULL, &d_imp->ctx);
    }else
        res = ma_context_init(NULL, 0, NULL, &d_imp->ctx);
    if( res != MA_SUCCESS )
    {
        d_err = QString("cannot initialize audio context: %1").arg(ma_result_description(res));
        return false;
    }
    d_imp->ctxOk = true;
    ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
    cfg.playback.format = ma_format_f32;
    cfg.playback.channels = 2;
    cfg.sampleRate = rate;
    cfg.periodSizeInFrames = period;
    cfg.dataCallback = Imp::callback;
    cfg.pUserData = d_imp;
    res = ma_device_init(&d_imp->ctx, &cfg, &d_imp->dev);
    if( res != MA_SUCCESS )
    {
        d_err = QString("cannot open audio device: %1").arg(ma_result_description(res));
        close();
        return false;
    }
    d_imp->devOk = true;
    res = ma_device_start(&d_imp->dev);
    if( res != MA_SUCCESS )
    {
        d_err = QString("cannot start audio device: %1").arg(ma_result_description(res));
        close();
        return false;
    }
    return true;
}

void AudioOut::close()
{
    if( d_imp->devOk )
        ma_device_uninit(&d_imp->dev);
    d_imp->devOk = false;
    if( d_imp->ctxOk )
        ma_context_uninit(&d_imp->ctx);
    d_imp->ctxOk = false;
}

bool AudioOut::isOpen() const
{
    return d_imp->devOk;
}

int AudioOut::takeLateBlocks()
{
    return d_imp->lateBlocks.fetchAndStoreOrdered(0);
}

QString AudioOut::deviceName() const
{
    if( !d_imp->devOk )
        return QString();
    char name[256];
    size_t len = 0;
    if( ma_device_get_name(&d_imp->dev, ma_device_type_playback, name, sizeof(name), &len) != MA_SUCCESS )
        return QString();
    return QString::fromUtf8(name, int(len));
}


