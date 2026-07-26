/*
* Copyright 2026 Rochus Keller <mailto:me@rochus-keller.ch>
*
*  This file is part of the Kanon algorithmic composition language project.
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

#include "ShnSequencer.h"
#include "ShnEvent.h"
#include <LjTools/Engine2.h>
#include <lua.hpp>
#include <QFile>
#include <QFileInfo>
#include <QDir>
using namespace Shn;

QString Sequencer::s_runtimeDir;
static Sequencer* s_inst = 0;

extern "C" void kan_emit(int type, int tick, int chan, int d1, int d2, int val)
{
    Sequencer::emitEvent(type, tick, chan, d1, d2, val);
}

Sequencer::Sequencer():d_lua(0),d_lastTick(0),d_usPerQuarter(500000),d_finished(true)
{
}

Sequencer::~Sequencer()
{
    if( s_inst == this )
        s_inst = 0;
    delete d_lua;
}

void Sequencer::emitEvent(int type, int tick, int chan, int d1, int d2, int val)
{
    if( s_inst == 0 )
        return;
    s_inst->put(Event(type, tick < 0 ? 0 : tick, chan, d1, d2, val));
}

void Sequencer::put(const Event& ev)
{
    Event e = ev;
    if( e.tick < d_lastTick )
        e.tick = d_lastTick;
    d_lastTick = e.tick;
    if( e.type == Event::Tempo && e.val > 0 )
        d_usPerQuarter = e.val;
    for( int i = 0; i < d_sinks.size(); i++ )
        d_sinks[i]->put(e);
}

bool Sequencer::loadRuntime(QByteArray& code)
{
    QFile f( s_runtimeDir.isEmpty() ? QString(":/runtime/Shannon.lua") :
                                      QDir(s_runtimeDir).absoluteFilePath("Shannon.lua") );
    if( !f.open(QIODevice::ReadOnly) )
    {
        d_err = QString("cannot open runtime %1").arg(f.fileName());
        return false;
    }
    code = f.readAll();
    return true;
}

bool Sequencer::load(const QString& pieceFile, quint32 seed, const QMap<QByteArray,QByteArray>& params)
{
    d_err.clear();
    d_finished = true;
    d_lastTick = 0;
    d_usPerQuarter = 500000;
    delete d_lua;
    d_lua = new Lua::Engine2();
    Lua::Engine2::setInst(d_lua);
    d_lua->addStdLibs();
    d_lua->addLibrary(Lua::Engine2::PACKAGE);
    d_lua->addLibrary(Lua::Engine2::IO);
    d_lua->addLibrary(Lua::Engine2::OS);
    d_lua->addLibrary(Lua::Engine2::BIT);
    d_lua->addLibrary(Lua::Engine2::JIT);
    d_lua->addLibrary(Lua::Engine2::FFI);
    d_lua->addLibrary(Lua::Engine2::DBG);
    d_lua->setPrintToStdout(true);
    s_inst = this;

    lua_State* L = d_lua->getCtx();
    lua_pushlightuserdata(L, (void*)kan_emit);
    lua_setglobal(L, "KAN_EMIT");
    lua_pushnumber(L, seed);
    lua_setglobal(L, "KAN_SEED");
    lua_newtable(L);
    QMap<QByteArray,QByteArray>::const_iterator i;
    for( i = params.begin(); i != params.end(); ++i )
    {
        lua_pushstring(L, i.value().constData());
        lua_setfield(L, -2, i.key().constData());
    }
    lua_setglobal(L, "KAN_PARAMS");

    QByteArray rt;
    if( !loadRuntime(rt) )
        return false;
    if( !d_lua->addPreloadLib(rt, "Shannon") )
    {
        d_err = QString::fromUtf8(d_lua->getLastError());
        return false;
    }
    const QFileInfo info(pieceFile);
    QByteArray cmd;
    if( info.suffix() == "luabc" )
    {
        // generated Kanon modules: preload all modules of the directory, then start the main module
        const QFileInfoList mods = info.absoluteDir().entryInfoList(QStringList() << "*.luabc", QDir::Files);
        foreach( const QFileInfo& m, mods )
        {
            QFile f(m.absoluteFilePath());
            if( !f.open(QIODevice::ReadOnly) || !d_lua->addPreloadLib(f.readAll(), m.completeBaseName().toUtf8()) )
            {
                d_err = QString("cannot load %1").arg(m.filePath());
                return false;
            }
        }
        cmd = "require('Shannon').main('" + info.completeBaseName().toUtf8() + "')";
    }else
    {
        QFile f(pieceFile);
        if( !f.open(QIODevice::ReadOnly) )
        {
            d_err = QString("cannot open %1").arg(pieceFile);
            return false;
        }
        cmd = f.readAll();
    }
    if( !d_lua->executeCmd(cmd, "@" + info.fileName().toUtf8()) )
    {
        d_err = QString::fromUtf8(d_lua->getLastError());
        return false;
    }
    d_finished = false;
    return true;
}

bool Sequencer::advance(quint32 untilTick)
{
    if( d_finished || d_lua == 0 )
        return false;
    lua_State* L = d_lua->getCtx();
    lua_getglobal(L, "debug");
    lua_getfield(L, -1, "traceback");
    lua_remove(L, -2);
    const int errf = lua_gettop(L);
    lua_getglobal(L, "require");
    lua_pushstring(L, "Shannon");
    if( lua_pcall(L, 1, 1, errf) != 0 )
    {
        d_err = QString::fromUtf8(lua_tostring(L, -1));
        lua_settop(L, errf - 1);
        d_finished = true;
        return false;
    }
    lua_getfield(L, -1, "run_until");
    lua_pushnumber(L, untilTick);
    if( lua_pcall(L, 1, 1, errf) != 0 )
    {
        d_err = QString::fromUtf8(lua_tostring(L, -1));
        lua_settop(L, errf - 1);
        d_finished = true;
        put(Event(Event::End, d_lastTick, 0, 0, 0));
        return false;
    }
    const bool alive = lua_toboolean(L, -1);
    lua_settop(L, errf - 1);
    if( !alive )
    {
        d_finished = true;
        put(Event(Event::End, d_lastTick, 0, 0, 0));
    }
    return true;
}

Player::Player(Sequencer* s, Clock* c, int lookaheadMs, QObject* parent):QThread(parent),
    d_seq(s),d_clock(c),d_lookahead(lookaheadMs),d_stop(false)
{
}

void Player::stop()
{
    d_stop = true;
    wait();
}

void Player::run()
{
    d_stop = false;
    while( !d_stop && !d_seq->isFinished() )
    {
        const double ticksPerMs = double(d_seq->ppq()) * 1000.0 / double(d_seq->usPerQuarter());
        const quint32 target = d_clock->currentTick() + quint32(d_lookahead * ticksPerMs);
        if( !d_seq->advance(target) )
        {
            d_err = d_seq->lastError();
            break;
        }
        QThread::msleep(5);
    }
}
