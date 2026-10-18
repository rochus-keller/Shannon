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

// adopted from Luon

#include "KanLjbcGen.h"
#include <LjTools/LuaJitHelper.h>
#include <LjTools/LuaJitComposer2.h>
#include <QIODevice>
#include <QFileInfo>
#include <QtDebug>
using namespace Kan;

static const char s_sKey = 0;

static inline quint32 line(const RowCol& pos)
{
    if( pos.d_row == 0 )
        return 0;
    return Lua::JitRowCol::packRowCol(pos.d_row, pos.d_col == 0 ? 1 : pos.d_col);
}

class LjbcGen::Imp
{
public:
    struct NoMoreFreeSlots {};
    struct Loop
    {
        QList<quint32> exits;
        int withDepth;
        Loop(int w = 0):withDepth(w){}
    };
    struct Ctx
    {
        Declaration* scope;
        Lua::JitComposer::SlotPool pool;
        QHash<const void*,int> locals;
        QHash<const void*,int> uvIdx;
        Lua::JitComposer::UpvalList uvs;
        QList<Loop> loops;
        QList<quint8> withs;
        bool captured;
        Ctx(Declaration* s = 0):scope(s),captured(false) {}
        int buySlots(int len = 1, bool call = false )
        {
            const int tmp = Lua::JitComposer::nextFreeSlot(pool,len, call );
            if( tmp < 0 )
                throw NoMoreFreeSlots();
            return tmp;
        }
        void sellSlots(quint8 base, int len = 1 )
        {
            Lua::JitComposer::releaseSlot(pool,base, len );
        }
    };
    struct Sig
    {
        QList<Declaration*> params;
        Type* ret;
        bool isProcess;
        Sig():ret(0),isProcess(false){}
    };
    struct Ev
    {
        qint64 t, d;
        int p, v;
    };
    struct PhState
    {
        int oct, vel;
        qint64 len, t;
        PhState():oct(4),vel(-1),len(Ticks::PerQuarter),t(0){}
    };

    QList<LjbcGen::Error> errors;
    Lua::JitComposer bc;
    QList<Ctx> ctx;
    Declaration* thisMod;
    QString path;
    QHash<Declaration*,Declaration*> imports; // module -> import decl

    Imp():thisMod(0) { bc.setUseRowColFormat(false); }

    void error(const RowCol& pos, const QString& msg)
    {
        errors << LjbcGen::Error(msg, pos, path);
    }

    static Type* deref(Type* t)
    {
        while( t && t->form == Type::NameRef )
            t = t->base;
        return t;
    }

    int cfs() const { return bc.getCallFrameSize(); }

    void emitJMP( qint16 offset, const RowCol& pos )
    {
        bc.JMP(Lua::JitComposer::currentHighWater(ctx.back().pool), offset, line(pos) );
    }

    int resolveUv(int lvl, const void* key, const QByteArray& name)
    {
        if( ctx[lvl].uvIdx.contains(key) )
            return ctx[lvl].uvIdx.value(key);
        Q_ASSERT( lvl > 0 );
        Lua::JitComposer::Upval u;
        u.d_name = name;
        if( ctx[lvl-1].locals.contains(key) )
        {
            u.d_isLocal = 1;
            u.d_uv = ctx[lvl-1].locals.value(key);
            ctx[lvl-1].captured = true;
        }else
        {
            u.d_isLocal = 0;
            u.d_uv = resolveUv(lvl-1, key, name);
        }
        ctx[lvl].uvs.append(u);
        const int i = ctx[lvl].uvs.size() - 1;
        ctx[lvl].uvIdx[key] = i;
        return i;
    }

    void fetch(quint8 dst, const void* key, const QByteArray& name, const RowCol& pos)
    {
        if( ctx.back().locals.contains(key) )
            bc.MOV(dst, ctx.back().locals.value(key), line(pos));
        else
            bc.UGET(dst, resolveUv(ctx.size()-1, key, name), line(pos));
    }

    void storeKey(const void* key, quint8 val, const QByteArray& name, const RowCol& pos)
    {
        if( ctx.back().locals.contains(key) )
            bc.MOV(ctx.back().locals.value(key), val, line(pos));
        else
            bc.USET(resolveUv(ctx.size()-1, key, name), val, line(pos));
    }

    void fetchS(quint8 dst, const RowCol& pos)
    {
        fetch(dst, &s_sKey, "S", pos);
    }

    int callSize(int nargs, int nret) const { return qMax(cfs() + nargs, nret); }

    int rtFunc(const char* name, int nargs, const RowCol& pos, int nret = 1)
    {
        const int base = ctx.back().buySlots(callSize(nargs, nret), true);
        fetchS(base, pos);
        bc.TGET(base, base, QByteArray(name), line(pos));
        return base;
    }

    void rtCall(int base, int nargs, int nret, int dst, const RowCol& pos)
    {
        bc.CALL(base, nret, nargs, line(pos));
        if( dst >= 0 && nret > 0 )
            bc.MOV(dst, base, line(pos));
        ctx.back().sellSlots(base, callSize(nargs, nret));
    }

    int arg(int base, int i) const { return base + cfs() + i; }

    static bool isLocal(Declaration* d)
    {
        return d->outer && d->outer->kind != Declaration::Module;
    }

    void fetchModuleOf(quint8 dst, Declaration* d, const RowCol& pos)
    {
        Declaration* m = d->getModule();
        if( m == thisMod || m == 0 )
            fetch(dst, thisMod, "M", pos);
        else
        {
            Declaration* imp = imports.value(m);
            if( imp == 0 )
                error(pos, QString("module of '%1' is not imported").arg(d->name.constData()));
            else
                fetch(dst, imp, imp->name, pos);
        }
    }

    void emitDeclRef(Declaration* d, quint8 dst, const RowCol& pos)
    {
        switch( d->kind )
        {
        case Declaration::LocalDecl:
        case Declaration::ParamDecl:
            fetch(dst, d, d->name, pos);
            break;
        case Declaration::VarDecl:
        case Declaration::Procedure:
        case Declaration::Process:
            if( isLocal(d) )
                fetch(dst, d, d->name, pos);
            else
            {
                fetchModuleOf(dst, d, pos);
                bc.TGET(dst, dst, d->name, line(pos));
            }
            break;
        case Declaration::EnvDecl:
            {
                const int base = rtFunc("ENV", 1, pos);
                bc.KSET(arg(base,0), QByteArray(EnvVar::name[d->id]).toLower(), line(pos));
                rtCall(base, 1, 1, dst, pos);
            }
            break;
        default:
            error(pos, QString("cannot generate a reference to '%1'").arg(d->name.constData()));
            bc.KNIL(dst, 1, line(pos));
        }
    }

    void emitConstValue(quint8 dst, const QVariant& v, Type* type, const RowCol& pos)
    {
        Type* t = deref(type);
        const int form = t ? (int)t->form : (int)BasicType::Nil;
        switch( form )
        {
        case BasicType::BOOLEAN:
            bc.KSET(dst, v.toBool(), line(pos));
            break;
        case BasicType::INTEGER:
            bc.KSET(dst, v.toLongLong(), line(pos));
            break;
        case BasicType::REAL:
            bc.KSET(dst, v.toDouble(), line(pos));
            break;
        case BasicType::STRING:
            bc.KSET(dst, v.toByteArray(), line(pos));
            break;
        case BasicType::PHRASE:
            emitPhrase(dst, v.value<PhraseElem*>(), pos);
            break;
        default:
            if( v.isValid() )
                error(pos, "unsupported constant");
            bc.KNIL(dst, 1, line(pos));
        }
    }

    static qint64 noteLen(PhraseElem* e, PhState& s)
    {
        qint64 l = e->lens.isEmpty() ? 0 : e->lens.first();
        if( l == 0 )
            l = s.len;
        else
            s.len = l;
        for( int i = 1; i < e->lens.size(); i++ )
            l += e->lens[i] ? e->lens[i] : s.len;
        return l;
    }

    void flatten(PhraseElem* e, PhState& s, QList<Ev>& out)
    {
        for( ; e; e = e->next )
        {
            switch( e->kind )
            {
            case PhraseElem::Note:
            case PhraseElem::Rest:
                for( int c = 0; c < e->count; c++ )
                {
                    Ev ev;
                    ev.t = s.t;
                    ev.d = noteLen(e, s);
                    ev.p = 12 * ( s.oct + 1 ) + e->pitch;
                    ev.v = s.vel;
                    if( e->kind == PhraseElem::Note )
                        out << ev;
                    s.t += ev.d;
                }
                break;
            case PhraseElem::Chord:
                for( int c = 0; c < e->count; c++ )
                {
                    const qint64 d = noteLen(e->sub, s);
                    QList<int> ps;
                    for( PhraseElem* n = e->sub; n; n = n->next )
                        ps << 12 * ( s.oct + 1 ) + n->pitch;
                    foreach( int p, ps )
                    {
                        Ev ev;
                        ev.t = s.t;
                        ev.d = d;
                        ev.p = p;
                        ev.v = s.vel;
                        out << ev;
                    }
                    s.t += d;
                }
                break;
            case PhraseElem::Octave:
                s.oct = e->val;
                break;
            case PhraseElem::Up:
                s.oct++;
                break;
            case PhraseElem::Down:
                s.oct--;
                break;
            case PhraseElem::Dynamic:
                s.vel = e->val;
                break;
            case PhraseElem::Group:
                for( int c = 0; c < e->count; c++ )
                    flatten(e->sub, s, out);
                break;
            }
        }
    }

    void emitPhrase(quint8 dst, PhraseElem* e, const RowCol& pos)
    {
        PhState s;
        QList<Ev> evs;
        flatten(e, s, evs);
        Lua::JitBytecode::ConstTable t;
        t.d_hash[QByteArray("len")] = (int)s.t;
        t.d_hash[QByteArray("n")] = evs.size();
        foreach( const Ev& ev, evs )
        {
            t.d_array << (int)ev.t << ev.p << (int)ev.d << ev.v;
        }
        bc.TDUP(dst, QVariant::fromValue(t), line(pos));
    }

    int localSlot(Expression* e)
    {
        if( e->kind != Expression::DeclRef )
            return -1;
        Declaration* d = e->val.value<Declaration*>();
        if( d && ( d->kind == Declaration::LocalDecl || d->kind == Declaration::ParamDecl ) &&
                ctx.back().locals.contains(d) )
            return ctx.back().locals.value(d);
        return -1;
    }

    static bool foldable(Expression* e)
    {
        if( !e->val.isValid() || e->type == 0 )
            return false;
        switch( e->kind )
        {
        case Expression::Plus: case Expression::Minus: case Expression::Not:
        case Expression::Eq: case Expression::Neq: case Expression::Lt: case Expression::Leq:
        case Expression::Gt: case Expression::Geq: case Expression::Add: case Expression::Sub:
        case Expression::Or: case Expression::Mul: case Expression::Fdiv: case Expression::Div:
        case Expression::Mod: case Expression::And: case Expression::Call:
            break;
        default:
            return false;
        }
        Type* t = deref(e->type);
        return t && ( t->form == BasicType::BOOLEAN || t->form == BasicType::INTEGER ||
                      t->form == BasicType::REAL || t->form == BasicType::STRING );
    }

    void emitOperand(Expression* e, int& slot, bool& temp)
    {
        slot = localSlot(e);
        temp = slot < 0;
        if( temp )
        {
            slot = ctx.back().buySlots(1);
            emitExpr(e, slot);
        }
    }

    void emitExpr(Expression* e, quint8 dst)
    {
        if( e == 0 )
        {
            bc.KNIL(dst, 1);
            return;
        }
        if( foldable(e) )
        {
            emitConstValue(dst, e->val, e->type, e->pos);
            return;
        }
        switch( e->kind )
        {
        case Expression::Literal:
        case Expression::ConstVal:
            emitConstValue(dst, e->val, e->type, e->pos);
            break;
        case Expression::PhraseLit:
            emitPhrase(dst, e->val.value<PhraseElem*>(), e->pos);
            break;
        case Expression::DeclRef:
            emitDeclRef(e->val.value<Declaration*>(), dst, e->pos);
            break;
        case Expression::Select:
            emitExpr(e->lhs, dst);
            bc.TGET(dst, dst, e->val.value<Declaration*>()->name, line(e->pos));
            break;
        case Expression::Index:
            {
                emitExpr(e->lhs, dst);
                int i; bool tmp;
                emitOperand(e->rhs, i, tmp);
                bc.TGET(dst, dst, (quint8)i, line(e->pos));
                if( tmp )
                    ctx.back().sellSlots(i);
            }
            break;
        case Expression::Plus:
            emitExpr(e->lhs, dst);
            break;
        case Expression::Minus:
            emitExpr(e->lhs, dst);
            bc.UNM(dst, dst, line(e->pos));
            break;
        case Expression::Not:
            emitExpr(e->lhs, dst);
            bc.NOT(dst, dst, line(e->pos));
            break;
        case Expression::Eq: case Expression::Neq: case Expression::Lt:
        case Expression::Leq: case Expression::Gt: case Expression::Geq:
            emitRelation(e, dst);
            break;
        case Expression::Add: case Expression::Sub: case Expression::Mul:
        case Expression::Fdiv: case Expression::Div: case Expression::Mod:
            emitArith(e, dst);
            break;
        case Expression::And:
            if( isPhrase(e->lhs) )
                emitRtBinary("PHPAR", e->lhs, e->rhs, dst, e->pos);
            else
                emitLogic(e, dst);
            break;
        case Expression::Or:
            emitLogic(e, dst);
            break;
        case Expression::Call:
            emitCall(e, dst);
            break;
        case Expression::Start:
            emitStart(e, dst);
            break;
        case Expression::Constructor:
            emitConstructor(e, dst);
            break;
        default:
            error(e->pos, "cannot generate code for this expression");
            bc.KNIL(dst, 1, line(e->pos));
        }
    }

    static bool isPhrase(Expression* e)
    {
        Type* t = deref(e->type);
        return t && t->form == BasicType::PHRASE;
    }

    static bool isString(Expression* e)
    {
        Type* t = deref(e->type);
        return t && t->form == BasicType::STRING;
    }

    void jumpTrueFalse(quint8 res, const RowCol& pos)
    {
        emitJMP(0, pos);
        const quint32 pc1 = bc.getCurPc();
        bc.KSET(res, false, line(pos));
        emitJMP(0, pos);
        const quint32 pc2 = bc.getCurPc();
        bc.patch(pc1);
        bc.KSET(res, true, line(pos));
        bc.patch(pc2);
    }

    void emitRelation(Expression* e, quint8 dst)
    {
        int l, r; bool lt, rt;
        emitOperand(e->lhs, l, lt);
        emitOperand(e->rhs, r, rt);
        const quint32 ln = line(e->pos);
        switch( e->kind )
        {
        case Expression::Eq: bc.ISEQ(l, r, ln); break;
        case Expression::Neq: bc.ISNE(l, r, ln); break;
        case Expression::Lt: bc.ISLT(l, r, ln); break;
        case Expression::Leq: bc.ISLE(l, r, ln); break;
        case Expression::Gt: bc.ISGT(l, r, ln); break;
        case Expression::Geq: bc.ISGE(l, r, ln); break;
        }
        jumpTrueFalse(dst, e->pos);
        if( rt )
            ctx.back().sellSlots(r);
        if( lt )
            ctx.back().sellSlots(l);
    }

    void emitRtBinary(const char* fn, Expression* a, Expression* b, quint8 dst, const RowCol& pos)
    {
        const int base = rtFunc(fn, 2, pos);
        emitExpr(a, arg(base,0));
        emitExpr(b, arg(base,1));
        rtCall(base, 2, 1, dst, pos);
    }

    void emitArith(Expression* e, quint8 dst)
    {
        if( isPhrase(e->lhs) || isPhrase(e->rhs) )
        {
            if( e->kind == Expression::Add )
                emitRtBinary("PHSEQ", e->lhs, e->rhs, dst, e->pos);
            else if( isPhrase(e->lhs) )
                emitRtBinary("PHREP", e->lhs, e->rhs, dst, e->pos);
            else
                emitRtBinary("PHREP", e->rhs, e->lhs, dst, e->pos);
            return;
        }
        if( e->kind == Expression::Div )
        {
            emitRtBinary("DIV", e->lhs, e->rhs, dst, e->pos);
            return;
        }
        if( e->kind == Expression::Add && isString(e->lhs) )
        {
            const int base = ctx.back().buySlots(2);
            emitExpr(e->lhs, base);
            emitExpr(e->rhs, base+1);
            bc.CAT(dst, base, base+1, line(e->pos));
            ctx.back().sellSlots(base, 2);
            return;
        }
        emitExpr(e->lhs, dst);
        int r; bool rt;
        emitOperand(e->rhs, r, rt);
        const quint32 ln = line(e->pos);
        switch( e->kind )
        {
        case Expression::Add: bc.ADD(dst, dst, (quint8)r, ln); break;
        case Expression::Sub: bc.SUB(dst, dst, (quint8)r, ln); break;
        case Expression::Mul: bc.MUL(dst, dst, (quint8)r, ln); break;
        case Expression::Fdiv: bc.DIV(dst, dst, (quint8)r, ln); break;
        case Expression::Mod: bc.MOD(dst, dst, (quint8)r, ln); break;
        }
        if( rt )
            ctx.back().sellSlots(r);
    }

    void emitLogic(Expression* e, quint8 dst)
    {
        emitExpr(e->lhs, dst);
        if( e->kind == Expression::And )
            bc.ISF(dst, line(e->pos));
        else
            bc.IST(dst, line(e->pos));
        emitJMP(0, e->pos);
        const quint32 pc = bc.getCurPc();
        emitExpr(e->rhs, dst);
        bc.patch(pc);
    }

    void setIndex(quint8 val, quint8 table, int i, const RowCol& pos)
    {
        if( i < 256 )
            bc.TSETi(val, table, i, line(pos));
        else
        {
            const int k = ctx.back().buySlots(1);
            bc.KSET(k, i, line(pos));
            bc.TSET(val, table, (quint8)k, line(pos));
            ctx.back().sellSlots(k);
        }
    }

    void emitConstructor(Expression* e, quint8 dst)
    {
        bc.TNEW(dst, 0, 0, line(e->pos));
        const int tmp = ctx.back().buySlots(1);
        int n = 0;
        for( Expression* x = e->rhs; x; x = x->next, n++ )
        {
            emitExpr(x, tmp);
            setIndex(tmp, dst, n, x->pos);
        }
        bc.KSET(tmp, n, line(e->pos));
        bc.TSET(tmp, dst, QByteArray("n"), line(e->pos));
        ctx.back().sellSlots(tmp);
    }

    Sig signatureOf(Expression* f)
    {
        Sig s;
        Declaration* d = f->kind == Expression::DeclRef ? f->val.value<Declaration*>() : 0;
        if( d && ( d->kind == Declaration::Procedure || d->kind == Declaration::Process ) )
        {
            s.params = d->getParams();
            s.ret = d->type;
            s.isProcess = d->kind == Declaration::Process;
        }else
        {
            Type* t = deref(f->type);
            if( t )
            {
                s.params = t->subs;
                s.ret = t->base;
                s.isProcess = t->form == Type::Process;
            }
        }
        Type* r = deref(s.ret);
        if( r && ( r->form == BasicType::NoType || r->form == BasicType::Undefined ) )
            s.ret = 0;
        return s;
    }

    static Declaration* builtinOf(Expression* f)
    {
        Declaration* d = f->kind == Expression::DeclRef ? f->val.value<Declaration*>() : 0;
        return d && d->kind == Declaration::Builtin ? d : 0;
    }

    void emitCall(Expression* e, int dst)
    {
        Declaration* b = builtinOf(e->lhs);
        if( b )
        {
            emitBuiltin(e, b->id, dst);
            return;
        }
        const Sig s = signatureOf(e->lhs);
        const ExpList args = Expression::getList(e->rhs);
        int nvar = 0;
        for( int i = 0; i < s.params.size(); i++ )
            if( s.params[i]->varParam )
                nvar++;
        const int off = s.isProcess ? 1 : 0;
        const int nargs = args.size() + off;
        const int nret = ( s.ret ? 1 : 0 ) + nvar;
        int base;
        if( s.isProcess )
        {
            base = rtFunc("CALL", nargs, e->pos, nret);
            emitExpr(e->lhs, arg(base,0));
        }else
        {
            base = ctx.back().buySlots(callSize(nargs, nret), true);
            emitExpr(e->lhs, base);
        }
        for( int i = 0; i < args.size(); i++ )
            emitExpr(args[i], arg(base, i + off));
        bc.CALL(base, nret, nargs, line(e->pos));
        int k = 0;
        if( s.ret )
        {
            if( dst >= 0 )
                bc.MOV(dst, base, line(e->pos));
            k++;
        }
        for( int i = 0; i < s.params.size() && i < args.size(); i++ )
            if( s.params[i]->varParam )
                store(args[i], base + k++);
        ctx.back().sellSlots(base, callSize(nargs, nret));
    }

    void emitStart(Expression* e, quint8 dst)
    {
        Expression* c = e->lhs;
        if( c == 0 || c->kind != Expression::Call || builtinOf(c->lhs) )
        {
            error(e->pos, "START requires a process call");
            return;
        }
        const ExpList args = Expression::getList(c->rhs);
        const int base = rtFunc("start", args.size() + 1, e->pos);
        emitExpr(c->lhs, arg(base,0));
        for( int i = 0; i < args.size(); i++ )
            emitExpr(args[i], arg(base, i + 1));
        rtCall(base, args.size() + 1, 1, dst, e->pos);
    }

    void store(Expression* lhs, quint8 val)
    {
        switch( lhs->kind )
        {
        case Expression::DeclRef:
            {
                Declaration* d = lhs->val.value<Declaration*>();
                if( isLocal(d) )
                    storeKey(d, val, d->name, lhs->pos);
                else
                {
                    const int t = ctx.back().buySlots(1);
                    fetchModuleOf(t, d, lhs->pos);
                    bc.TSET(val, t, d->name, line(lhs->pos));
                    ctx.back().sellSlots(t);
                }
            }
            break;
        case Expression::Select:
            {
                const int t = ctx.back().buySlots(1);
                emitExpr(lhs->lhs, t);
                bc.TSET(val, t, lhs->val.value<Declaration*>()->name, line(lhs->pos));
                ctx.back().sellSlots(t);
            }
            break;
        case Expression::Index:
            {
                const int t = ctx.back().buySlots(1);
                emitExpr(lhs->lhs, t);
                int i; bool tmp;
                emitOperand(lhs->rhs, i, tmp);
                bc.TSET(val, t, (quint8)i, line(lhs->pos));
                if( tmp )
                    ctx.back().sellSlots(i);
                ctx.back().sellSlots(t);
            }
            break;
        default:
            error(lhs->pos, "expression is not assignable");
        }
    }

    void emitRtArgs(const char* fn, const ExpList& args, int dst, const RowCol& pos, int nret)
    {
        const int base = rtFunc(fn, args.size(), pos, nret);
        for( int i = 0; i < args.size(); i++ )
            emitExpr(args[i], arg(base, i));
        rtCall(base, args.size(), nret, dst, pos);
    }

    void emitBuiltin(Expression* e, int id, int dst)
    {
        const ExpList a = Expression::getList(e->rhs);
        const RowCol& pos = e->pos;
        const int res = dst >= 0 ? dst : -1;
        switch( id )
        {
        case Builtin::FLT:
            if( res >= 0 )
                emitExpr(a[0], res);
            break;
        case Builtin::LEN:
        case Builtin::LENGTH:
            if( res >= 0 )
            {
                emitExpr(a[0], res);
                bc.TGET(res, res, QByteArray(id == Builtin::LEN ? "n" : "len"), line(pos));
            }
            break;
        case Builtin::NOW:
            if( res >= 0 )
            {
                fetchS(res, pos);
                bc.TGET(res, res, QByteArray("now"), line(pos));
            }
            break;
        case Builtin::INC:
        case Builtin::DEC:
            {
                const int t = ctx.back().buySlots(1);
                emitExpr(a[0], t);
                int r = -1; bool rt = false;
                if( a.size() > 1 )
                    emitOperand(a[1], r, rt);
                if( id == Builtin::INC )
                {
                    if( r >= 0 ) bc.ADD(t, t, (quint8)r, line(pos)); else addConst(t, 1, pos);
                }else
                {
                    if( r >= 0 ) bc.SUB(t, t, (quint8)r, line(pos)); else addConst(t, -1, pos);
                }
                if( rt )
                    ctx.back().sellSlots(r);
                store(a[0], t);
                ctx.back().sellSlots(t);
            }
            break;
        case Builtin::NEW:
            {
                Type* t = deref(a[0]->type);
                const int v = ctx.back().buySlots(1);
                if( t->form == Type::Record )
                    emitNewRecord(v, t, pos);
                else if( t->expr )
                    emitInitializer(v, t, pos);
                else
                {
                    const int n = ctx.back().buySlots(1);
                    emitExpr(a[1], n);
                    emitNewArray(v, n, deref(t->base), pos);
                    ctx.back().sellSlots(n);
                }
                store(a[0], v);
                ctx.back().sellSlots(v);
            }
            break;
        case Builtin::AWAIT:
            {
                const int t = ctx.back().buySlots(1);
                emitRtArgs("AWAIT", ExpList() << a[0], t, pos, 1);
                if( a.size() > 1 )
                    store(a[1], t);
                ctx.back().sellSlots(t);
            }
            break;
        case Builtin::ASSERT:
            {
                const int base = rtFunc("ASSERT", 2, pos, 0);
                emitExpr(a[0], arg(base,0));
                bc.KSET(arg(base,1), QString("%1:%2").arg(QFileInfo(path).fileName()).
                        arg(pos.d_row).toUtf8(), line(pos));
                rtCall(base, 2, 0, -1, pos);
            }
            break;
        default:
            {
                const bool fn = id <= Builtin::SQRT;
                emitRtArgs(Builtin::name[id], a, fn ? res : -1, pos, fn ? 1 : 0);
            }
        }
    }

    bool needsInit(Type* t)
    {
        t = deref(t);
        if( t == 0 )
            return false;
        switch( t->form )
        {
        case BasicType::BOOLEAN: case BasicType::INTEGER: case BasicType::REAL: case BasicType::STRING:
        case Type::Signal:
            return true;
        case Type::Array:
            return t->expr != 0;
        }
        return false;
    }

    void emitInitializer(quint8 dst, Type* type, const RowCol& pos)
    {
        Type* t = deref(type);
        switch( t ? (int)t->form : 0 )
        {
        case BasicType::BOOLEAN:
            bc.KSET(dst, false, line(pos));
            break;
        case BasicType::INTEGER:
            bc.KSET(dst, 0, line(pos));
            break;
        case BasicType::REAL:
            bc.KSET(dst, 0.0, line(pos));
            break;
        case BasicType::STRING:
            bc.KSET(dst, QByteArray(""), line(pos));
            break;
        case Type::Signal:
            {
                const int base = rtFunc("signal", 0, pos);
                rtCall(base, 0, 1, dst, pos);
            }
            break;
        case Type::Array:
            if( t->expr && t->expr->val.isValid() )
            {
                const int n = ctx.back().buySlots(1);
                bc.KSET(n, t->expr->val.toLongLong(), line(pos));
                emitNewArray(dst, n, deref(t->base), pos);
                ctx.back().sellSlots(n);
                break;
            }
            // else fall through
        default:
            bc.KNIL(dst, 1, line(pos));
        }
    }

    void emitNewArray(quint8 dst, quint8 n, Type* et, const RowCol& pos)
    {
        Type* t = deref(et);
        const bool structured = t && ( t->form == Type::Signal || ( t->form == Type::Array && t->expr ) );
        const int nargs = structured ? 3 : 2;
        const int base = rtFunc("NEWARRAY", nargs, pos);
        bc.MOV(arg(base,0), n, line(pos));
        if( structured )
        {
            bc.KNIL(arg(base,1), 1, line(pos));
            ctx.push_back(Ctx(ctx.back().scope));
            const int id = bc.openFunction(0, path.toUtf8(), line(pos), line(pos));
            const int v = ctx.back().buySlots(1);
            emitInitializer(v, t, pos);
            bc.RET(v, 1, line(pos));
            closeCtx();
            bc.FNEW(arg(base,2), id, line(pos));
        }else if( needsInit(t) )
            emitInitializer(arg(base,1), t, pos);
        else
            bc.KNIL(arg(base,1), 1, line(pos));
        rtCall(base, nargs, 1, dst, pos);
    }

    void emitNewRecord(quint8 dst, Type* t, const RowCol& pos)
    {
        bc.TNEW(dst, 0, 0, line(pos));
        const int v = ctx.back().buySlots(1);
        foreach( Declaration* f, t->subs )
        {
            if( !needsInit(f->type) )
                continue;
            emitInitializer(v, f->type, pos);
            bc.TSET(v, dst, f->name, line(pos));
        }
        ctx.back().sellSlots(v);
    }

    void closeCtx()
    {
        bc.setUpvals(ctx.back().uvs);
        bc.closeFunction(ctx.back().pool.d_frameSize);
        ctx.pop_back();
    }

    void statSeq(Statement* s)
    {
        while( s )
        {
            emitStatement(s);
            s = s->getNext();
        }
    }

    quint32 condJump(Expression* cond, const RowCol& pos)
    {
        const int t = ctx.back().buySlots(1);
        emitExpr(cond, t);
        bc.ISF(t, line(pos));
        ctx.back().sellSlots(t);
        emitJMP(0, pos);
        return bc.getCurPc();
    }

    void emitIf(Statement* s)
    {
        QList<quint32> ends;
        quint32 next = condJump(s->rhs, s->pos);
        statSeq(s->body);
        emitJMP(0, s->pos);
        ends << bc.getCurPc();
        bc.patch(next);
        while( s->getNext() && s->getNext()->kind == Statement::Elsif )
        {
            s = s->getNext();
            next = condJump(s->rhs, s->pos);
            statSeq(s->body);
            emitJMP(0, s->pos);
            ends << bc.getCurPc();
            bc.patch(next);
        }
        if( s->getNext() && s->getNext()->kind == Statement::Else )
            statSeq(s->getNext()->body);
        foreach( quint32 pc, ends )
            bc.patch(pc);
    }

    void emitWhile(Statement* s)
    {
        bc.LOOP(ctx.back().pool.d_frameSize, 0, line(s->pos));
        const quint32 start = bc.getCurPc();
        const quint32 out = condJump(s->rhs, s->pos);
        statSeq(s->body);
        bc.patch(start);
        emitJMP(start - bc.getCurPc() - 2, s->pos);
        bc.patch(out);
    }

    void emitLoop(Statement* s)
    {
        ctx.back().loops.append(Loop(ctx.back().withs.size()));
        bc.LOOP(ctx.back().pool.d_frameSize, 0, line(s->pos));
        const quint32 start = bc.getCurPc();
        statSeq(s->body);
        bc.patch(start);
        emitJMP(start - bc.getCurPc() - 2, s->pos);
        const Loop l = ctx.back().loops.takeLast();
        foreach( quint32 pc, l.exits )
            bc.patch(pc);
    }

    void emitExit(Statement* s)
    {
        if( ctx.back().loops.isEmpty() )
        {
            error(s->pos, "EXIT outside of LOOP");
            return;
        }
        const int w = ctx.back().loops.back().withDepth;
        if( ctx.back().withs.size() > w )
            emitWithPop(ctx.back().withs[w], s->pos);
        emitJMP(0, s->pos);
        ctx.back().loops.back().exits << bc.getCurPc();
    }

    void addConst(quint8 t, qint64 k, const RowCol& pos)
    {
        const int tmp = ctx.back().buySlots(1);
        bc.KSET(tmp, k, line(pos));
        bc.ADD(t, t, (quint8)tmp, line(pos));
        ctx.back().sellSlots(tmp);
    }

    void emitFor(Statement* s)
    {
        Statement* by = s->getNext();
        const int t = ctx.back().buySlots(1);
        emitExpr(s->rhs, t);
        store(s->lhs, t);
        const int to = ctx.back().buySlots(1);
        emitExpr(by->lhs, to);
        qint64 step = 1;
        if( by->rhs )
            step = by->rhs->val.toLongLong();
        bc.LOOP(ctx.back().pool.d_frameSize, 0, line(s->pos));
        const quint32 start = bc.getCurPc();
        emitExpr(s->lhs, t);
        if( step > 0 )
            bc.ISGT(t, to, line(s->pos));
        else
            bc.ISLT(t, to, line(s->pos));
        emitJMP(0, s->pos);
        const quint32 out = bc.getCurPc();
        statSeq(s->body);
        emitExpr(s->lhs, t);
        addConst(t, step, s->pos);
        store(s->lhs, t);
        bc.patch(start);
        emitJMP(start - bc.getCurPc() - 2, s->pos);
        bc.patch(out);
        ctx.back().sellSlots(to);
        ctx.back().sellSlots(t);
    }

    void emitReturn(Expression* what, const RowCol& pos)
    {
        Declaration* p = ctx.back().scope;
        QList<Declaration*> vars;
        if( p->kind == Declaration::Procedure || p->kind == Declaration::Process )
            foreach( Declaration* d, p->getParams() )
                if( d->varParam )
                    vars << d;
        const int n = ( what ? 1 : 0 ) + vars.size();
        int base = 0;
        if( n )
        {
            base = ctx.back().buySlots(n);
            int k = 0;
            if( what )
                emitExpr(what, base + k++);
            foreach( Declaration* d, vars )
                bc.MOV(base + k++, ctx.back().locals.value(d), line(pos));
        }
        if( ctx.back().captured )
            bc.UCLO(0, 0, line(pos));
        if( n )
        {
            bc.RET(base, n, line(pos));
            ctx.back().sellSlots(base, n);
        }else
            bc.RET(line(pos));
    }

    void emitPar(Statement* s)
    {
        const int tbl = ctx.back().buySlots(1);
        bc.TNEW(tbl, 0, 0, line(s->pos));
        const int f = ctx.back().buySlots(1);
        int i = 1;
        for( Statement* b = s->body; b; b = b->getNext() )
        {
            if( b->kind != Statement::Branch )
                continue;
            const int id = emitBranch(b);
            bc.FNEW(f, id, line(b->pos));
            setIndex(f, tbl, i++, b->pos);
        }
        int nargs = 1;
        if( s->rhs )
        {
            nargs = 2;
            Type* t = deref(s->rhs->type);
            bc.TNEW(f, 0, 0, line(s->pos));
            const int v = ctx.back().buySlots(1);
            emitExpr(s->rhs, v);
            bc.TSET(v, f, QByteArray(t && t->form == Type::Signal ? "untilsig" : "dur"), line(s->pos));
            ctx.back().sellSlots(v);
        }
        const int base = rtFunc("par", nargs, s->pos, 0);
        bc.MOV(arg(base,0), tbl, line(s->pos));
        if( nargs == 2 )
            bc.MOV(arg(base,1), f, line(s->pos));
        rtCall(base, nargs, 0, -1, s->pos);
        ctx.back().sellSlots(f);
        ctx.back().sellSlots(tbl);
    }

    int emitBranch(Statement* b)
    {
        ctx.push_back(Ctx(ctx.back().scope));
        const int id = bc.openFunction(0, path.toUtf8(), line(b->pos), line(b->pos));
        statSeq(b->body);
        bc.RET(line(b->pos));
        closeCtx();
        return id;
    }

    void emitWithPop(quint8 old, const RowCol& pos)
    {
        const int base = rtFunc("withpop", 1, pos, 0);
        bc.MOV(arg(base,0), old, line(pos));
        rtCall(base, 1, 0, -1, pos);
    }

    void emitWith(Statement* s)
    {
        const int tbl = ctx.back().buySlots(1);
        bc.TNEW(tbl, 0, 0, line(s->pos));
        const int v = ctx.back().buySlots(1);
        Expression* n = s->lhs;
        Expression* e = s->rhs;
        while( n && e )
        {
            Declaration* d = n->kind == Expression::DeclRef ? n->val.value<Declaration*>() : 0;
            if( d == 0 || d->kind != Declaration::EnvDecl )
                error(n->pos, "WITH requires an environment variable");
            else
            {
                emitExpr(e, v);
                bc.TSET(v, tbl, QByteArray(EnvVar::name[d->id]).toLower(), line(n->pos));
            }
            n = n->next;
            e = e->next;
        }
        ctx.back().sellSlots(v);
        const int old = ctx.back().buySlots(1);
        const int base = rtFunc("withpush", 1, s->pos);
        bc.MOV(arg(base,0), tbl, line(s->pos));
        rtCall(base, 1, 1, old, s->pos);
        ctx.back().withs.append(old);
        statSeq(s->body);
        ctx.back().withs.pop_back();
        emitWithPop(old, s->pos);
        ctx.back().sellSlots(old);
        ctx.back().sellSlots(tbl);
    }

    void emitStatement(Statement* s)
    {
        switch( s->kind )
        {
        case Statement::Assig:
            {
                const int t = ctx.back().buySlots(1);
                emitExpr(s->rhs, t);
                store(s->lhs, t);
                ctx.back().sellSlots(t);
            }
            break;
        case Statement::Call:
            emitCall(s->lhs, -1);
            break;
        case Statement::Start:
            {
                const int t = ctx.back().buySlots(1);
                emitStart(s->lhs, t);
                ctx.back().sellSlots(t);
            }
            break;
        case Statement::If:
            emitIf(s);
            break;
        case Statement::While:
            emitWhile(s);
            break;
        case Statement::ForAssig:
            emitFor(s);
            break;
        case Statement::Loop:
            emitLoop(s);
            break;
        case Statement::Exit:
            emitExit(s);
            break;
        case Statement::Return:
            emitReturn(s->rhs, s->pos);
            break;
        case Statement::Par:
            emitPar(s);
            break;
        case Statement::With:
            emitWith(s);
            break;
        default:
            break; // Elsif, Else, ForToBy, End are handled by their heads
        }
    }

    void emitBodyStats(Declaration* p)
    {
        Statement* s = p->body;
        bool returned = false;
        while( s && s->kind != Statement::End )
        {
            emitStatement(s);
            returned = s->kind == Statement::Return;
            s = s->getNext();
        }
        if( !returned )
            emitReturn(0, p->getEndPos());
    }

    int emitProcedure(Declaration* p)
    {
        const QList<Declaration*> params = p->getParams();
        ctx.push_back(Ctx(p));
        const int id = bc.openFunction(params.size(), path.toUtf8(), line(p->pos), line(p->getEndPos()));
        foreach( Declaration* d, params )
            ctx.back().locals[d] = ctx.back().buySlots(1);
        QList<Declaration*> procs;
        for( Declaration* d = p->link; d; d = d->getNext() )
        {
            if( d->kind == Declaration::LocalDecl )
            {
                const int slot = ctx.back().buySlots(1);
                ctx.back().locals[d] = slot;
                emitInitializer(slot, d->type, d->pos);
            }else if( d->kind == Declaration::Procedure || d->kind == Declaration::Process )
            {
                ctx.back().locals[d] = ctx.back().buySlots(1);
                procs << d;
            }
        }
        foreach( Declaration* d, procs )
        {
            const int sub = emitProcedure(d);
            bc.FNEW(ctx.back().locals.value(d), sub, line(d->pos));
        }
        emitBodyStats(p);
        closeCtx();
        return id;
    }

    bool visitModule(Declaration* m, QIODevice* out)
    {
        thisMod = m;
        path = m->data.value<ModuleData>().source;
        const RowCol end = m->data.value<ModuleData>().end;
        ctx.push_back(Ctx(m));
        bc.openFunction(0, path.toUtf8(), line(m->pos), line(end));

        const int s = ctx.back().buySlots(1);
        {
            const int base = ctx.back().buySlots(callSize(1, 1), true);
            bc.GGET(base, QByteArray("require"), line(m->pos));
            bc.KSET(arg(base,0), QByteArray("Shannon"), line(m->pos));
            rtCall(base, 1, 1, s, m->pos);
        }
        ctx.back().locals[&s_sKey] = s;
        const int mt = ctx.back().buySlots(1);
        bc.TNEW(mt, 0, 0, line(m->pos));
        ctx.back().locals[m] = mt;
        const int tmp = ctx.back().buySlots(1);
        bc.KSET(tmp, m->name, line(m->pos));
        bc.TSET(tmp, mt, QByteArray("@name"), line(m->pos));

        for( Declaration* d = m->link; d; d = d->getNext() )
        {
            if( d->kind != Declaration::Import )
                continue;
            const Import imp = d->data.value<Import>();
            const int slot = ctx.back().buySlots(1);
            const int base = rtFunc("import", 1, d->pos);
            bc.KSET(arg(base,0), imp.name, line(d->pos));
            rtCall(base, 1, 1, slot, d->pos);
            ctx.back().locals[d] = slot;
            if( imp.resolved )
                imports[imp.resolved] = d;
        }
        for( Declaration* d = m->link; d; d = d->getNext() )
        {
            if( d->kind == Declaration::Procedure || d->kind == Declaration::Process )
            {
                const int id = emitProcedure(d);
                bc.FNEW(tmp, id, line(d->pos));
                bc.TSET(tmp, mt, d->name, line(d->pos));
            }else if( d->kind == Declaration::VarDecl )
            {
                emitInitializer(tmp, d->type, d->pos);
                bc.TSET(tmp, mt, d->name, line(d->pos));
            }
        }
        ctx.push_back(Ctx(m));
        const int id = bc.openFunction(0, path.toUtf8(), line(m->pos), line(end));
        emitBodyStats(m);
        closeCtx();
        bc.FNEW(tmp, id, line(m->pos));
        bc.TSET(tmp, mt, QByteArray("@begin"), line(m->pos));
        if( ctx.back().captured )
            bc.UCLO(0, 0, line(end));
        bc.RET(mt, 1, line(end));
        closeCtx();
        if( errors.isEmpty() )
            bc.write(out, path);
        return errors.isEmpty();
    }
};

LjbcGen::LjbcGen():imp(0)
{
}

LjbcGen::~LjbcGen()
{
    if( imp )
        delete imp;
}

bool LjbcGen::translate(Declaration* module, QIODevice* out, bool strip)
{
    Q_UNUSED(strip);
    if( imp )
        delete imp;
    imp = new Imp();
    if( module == 0 || module->hasErrors )
        return false;
    try
    {
        return imp->visitModule(module, out);
    }catch( const Imp::NoMoreFreeSlots& )
    {
        imp->error(module->pos, "out of free locals");
        return false;
    }
}

const QList<LjbcGen::Error>& LjbcGen::getErrors() const
{
    static QList<Error> none;
    return imp ? imp->errors : none;
}
