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

// single producer, single consumer, lock free

#include "ShnEventQueue.h"
#include <QThread>
using namespace Shn;

EventQueue::EventQueue(int log2size):d_head(0),d_tail(0)
{
    if( log2size < 4 )
        log2size = 4;
    d_buf.resize( 1 << log2size );
    d_mask = d_buf.size() - 1;
}

bool EventQueue::push(const Event& e)
{
    const int h = d_head.loadAcquire();
    const int next = ( h + 1 ) & d_mask;
    if( next == d_tail.loadAcquire() )
        return false;
    d_buf[h] = e;
    d_head.storeRelease(next);
    return true;
}

void EventQueue::put(const Event& e)
{
    // blocks while full
    while( !push(e) )
        QThread::msleep(1);
}

bool EventQueue::peek(Event& e) const
{
    const int t = d_tail.loadAcquire();
    if( t == d_head.loadAcquire() )
        return false;
    e = d_buf[t];
    return true;
}

void EventQueue::pop()
{
    const int t = d_tail.loadAcquire();
    if( t == d_head.loadAcquire() )
        return;
    d_tail.storeRelease( ( t + 1 ) & d_mask );
}

bool EventQueue::isEmpty() const
{
    return d_tail.loadAcquire() == d_head.loadAcquire();
}

void EventQueue::clear()
{
    // only if producer and consumer are idle
    d_head.storeRelease(0);
    d_tail.storeRelease(0);
}
