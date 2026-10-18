/*
*  Copyright (C) 2025 Rochus Keller (me@rochus-keller.ch)
*
*  This file is part of the Kanon algorithmic composition language project.
*
*  GNU Lesser General Public License Usage
*  This file may be used under the terms of the GNU Lesser
*  General Public License version 2.1 or version 3 as published by the Free
*  Software Foundation and appearing in the file LICENSE.LGPLv21 and
*  LICENSE.LGPLv3 included in the packaging of this file. Please review the
*  following information to ensure the GNU Lesser General Public License
*  requirements will be met: https://www.gnu.org/licenses/lgpl.html and
*  http://www.gnu.org/licenses/old-licenses/lgpl-2.1.html.
*/

#include "KanValidator2.h"
#include "KanToken.h"
#include <math.h>
using namespace Kan;

Validator2::Validator2(AstModel* mdl, Importer* imp, bool xref):mdl(mdl),imp(imp),module(0),inProcess(false),
    hasReturn(false),first(0),last(0)
{
    Q_ASSERT(mdl);
    if( xref )
        first = last = new Symbol();
}

Validator2::~Validator2()
{
    if( first )
    {
        last->next = 0;
        Symbol::deleteAll(first);
    }
}

Xref Validator2::takeXref()
{
    Xref res;
    if( first == 0 )
        return res;
    last->next = first; // close the circle
    res.syms = first;
    res.uses = xref;
    xref.clear();
    first = last = new Symbol();
    return res;
}

bool Validator2::validate(Declaration* module)
{
    Q_ASSERT(module);
    if( module->validated )
        return !module->hasErrors;
    errors.clear();
    this->module = module;
    sourcePath = module->data.value<ModuleData>().source;
    try
    {
        Module(module);
    }catch(...)
    {
    }
    module->validated = true;
    module->hasErrors = !errors.isEmpty();
    return errors.isEmpty();
}

void Validator2::Module(Declaration* module)
{
    scopeStack.push_back(module);
    markDecl(module, Symbol::Module);
    Declaration* d = module->link;
    if( d && d->kind == Declaration::Import )
        d = ImportList(d);
    DeclSeq(d);
    inProcess = true; // the module body is the root process
    loopDepth.push_back(0);
    Body(module->body);
    loopDepth.pop_back();
    scopeStack.pop_back();
}

Declaration* Validator2::ImportList(Declaration* import)
{
    while( import && import->kind == Declaration::Import )
    {
        ImportDecl(import);
        import = import->getNext();
    }
    return import;
}

void Validator2::ImportDecl(Declaration* import)
{
    import->validated = true;
    markDecl(import);
    Import i = import->data.value<Import>();
    Declaration* mod = 0;
    if( imp )
        mod = imp->loadModule(i);
    if( mod == 0 )
    {
        error(import->pos, QString("cannot import module '%1'").arg(i.name.constData()));
        return;
    }
    if( mod->hasErrors )
        error(import->pos, QString("imported module '%1' has errors").arg(i.name.constData()));
    import->link = mod->link;
    i.resolved = mod;
    import->data = QVariant::fromValue(i);
}

Declaration* Validator2::DeclSeq(Declaration* d)
{
    Declaration* first = d;
    while( d )
    {
        decl(d);
        d = d->getNext();
    }
    d = first;
    while( d )
    {
        if( d->kind == Declaration::Procedure || d->kind == Declaration::Process )
            ProcBody(d);
        d = d->getNext();
    }
    return 0;
}

void Validator2::decl(Declaration* d)
{
    if( d->validated )
        return;
    d->validated = true;
    if( d->kind != Declaration::Builtin && d->kind != Declaration::EnvDecl )
        markDecl(d);
    switch( d->kind )
    {
    case Declaration::ConstDecl:
        ConstDecl(d);
        break;
    case Declaration::TypeDecl:
        TypeDecl(d);
        break;
    case Declaration::VarDecl:
    case Declaration::LocalDecl:
    case Declaration::ParamDecl:
    case Declaration::Field:
        VarDecl(d);
        break;
    case Declaration::Procedure:
    case Declaration::Process:
        ProcDecl(d);
        break;
    default:
        break;
    }
}

void Validator2::ConstDecl(Declaration* d)
{
    if( !ConstExpr(d->expr) )
    {
        d->type = mdl->getType(BasicType::Undefined);
        return;
    }
    d->type = d->expr->type;
    d->data = d->expr->val;
}

void Validator2::TypeDecl(Declaration* d)
{
    Type_(d->type);
}

void Validator2::VarDecl(Declaration* d)
{
    Type_(d->type);
}

void Validator2::ProcDecl(Declaration* proc)
{
    Declaration* d = proc->link;
    while( d && d->kind == Declaration::ParamDecl )
    {
        decl(d);
        d = d->getNext();
    }
    Type_(proc->type);
}

void Validator2::ProcBody(Declaration* proc)
{
    scopeStack.push_back(proc);
    DeclSeq(proc->link);
    const bool outerInProcess = inProcess;
    const bool outerHasReturn = hasReturn;
    inProcess = proc->kind == Declaration::Process;
    hasReturn = false;
    loopDepth.push_back(0);
    Body(proc->body);
    loopDepth.pop_back();
    Type* rt = deref(proc->type);
    if( proc->kind == Declaration::Procedure && rt && rt->form != BasicType::NoType && !hasReturn )
        error(proc->pos, "function procedure has no RETURN");
    inProcess = outerInProcess;
    hasReturn = outerHasReturn;
    scopeStack.pop_back();
}

void Validator2::Type_(Type* t)
{
    if( t == 0 || t->validated )
        return;
    t->validated = true;
    switch( t->form )
    {
    case Type::NameRef:
        NamedType(t);
        break;
    case Type::Array:
        ArrayType(t);
        break;
    case Type::Record:
        RecordType(t);
        break;
    case Type::Proc:
    case Type::Process:
        ProcType(t);
        break;
    case Type::Signal:
        SignalType(t);
        break;
    default:
        break;
    }
}

void Validator2::NamedType(Type* t)
{
    Q_ASSERT(t->decl);
    const Qualident q = t->decl->data.value<Qualident>();
    ResolvedQ r = find(q, t->decl->pos);
    if( r.second == 0 )
        return;
    if( r.second->kind != Declaration::TypeDecl )
    {
        error(t->decl->pos, QString("'%1' is not a type").arg(q.second.constData()));
        return;
    }
    if( r.first == 0 )
        decl(r.second);
    t->base = r.second->type;
    if( deref(t) == 0 )
        error(t->decl->pos, "circular type declaration");
}

void Validator2::ArrayType(Type* t)
{
    if( t->expr )
    {
        if( ConstExpr(t->expr) )
        {
            if( !isInt(t->expr) || t->expr->val.toLongLong() <= 0 )
                error(t->expr->pos, "array length must be a positive integer constant");
        }
    }
    Type_(t->base);
}

void Validator2::RecordType(Type* t)
{
    for( int i = 0; i < t->subs.size(); i++ )
        decl(t->subs[i]);
}

void Validator2::ProcType(Type* t)
{
    for( int i = 0; i < t->subs.size(); i++ )
        decl(t->subs[i]);
    Type_(t->base);
}

void Validator2::SignalType(Type* t)
{
    Type_(t->base);
}

Type* Validator2::deref(Type* t) const
{
    int i = 0;
    while( t && t->form == Type::NameRef )
    {
        t = t->base;
        if( ++i > 100 )
            return 0;
    }
    return t;
}

bool Validator2::isInt(Expression* e) const
{
    Type* t = typeOf(e);
    return t && t->form == BasicType::INTEGER;
}

bool Validator2::isNum(Expression* e) const
{
    Type* t = typeOf(e);
    return t && t->isNumber();
}

bool Validator2::is(Expression* e, int form) const
{
    Type* t = typeOf(e);
    return t && t->form == form;
}

void Validator2::requireProcess(const RowCol& pos, const char* what)
{
    if( !inProcess )
        error(pos, QString("%1 is only allowed in a process or the module body").arg(what));
}

void Validator2::error(const RowCol& pos, const QString& msg)
{
    errors << Error(msg, pos, sourcePath);
}

Declaration* Validator2::find(const QByteArray& name) const
{
    for( int i = scopeStack.size() - 1; i >= 0; i-- )
    {
        Declaration* d = scopeStack[i]->find(name, false);
        if( d )
            return d;
    }
    return mdl->findDecl(name);
}

Validator2::ResolvedQ Validator2::find(const Qualident& q, const RowCol& pos)
{
    if( q.first.isEmpty() )
    {
        Declaration* d = find(q.second);
        if( d == 0 )
            error(pos, QString("cannot find declaration of '%1'").arg(q.second.constData()));
        else
            markRef(d, pos);
        return ResolvedQ(0,d);
    }
    Declaration* import = find(q.first);
    if( import == 0 || import->kind != Declaration::Import )
    {
        error(pos, QString("'%1' is not an imported module").arg(q.first.constData()));
        return ResolvedQ(import,0);
    }
    markRef(import, pos);
    Declaration* d = mdl->findDecl(import, q.second);
    if( d == 0 || !d->isPublic() )
    {
        if( import->link )
            error(pos, QString("module '%1' does not export '%2'").arg(q.first.constData()).arg(q.second.constData()));
        return ResolvedQ(import,0);
    }
    markRef(d, RowCol(pos.d_row, pos.d_col + q.first.size() + 1));
    return ResolvedQ(import,d);
}

bool Validator2::sameType(Type* lhs, Type* rhs) const
{
    lhs = deref(lhs);
    rhs = deref(rhs);
    if( lhs == 0 || rhs == 0 )
        return false;
    if( lhs == rhs )
        return true;
    if( lhs->form != rhs->form )
        return false;
    switch( lhs->form )
    {
    case Type::Array:
        // structural for anonymous arrays, e.g. ARRAY OF INTEGER params and constructors
        if( lhs->expr && rhs->expr && lhs->expr->val != rhs->expr->val )
            return false;
        return sameType(lhs->base, rhs->base);
    case Type::Proc:
    case Type::Process:
        return matchFormals(lhs->subs, rhs->subs) && sameType(lhs->base, rhs->base);
    case Type::Signal:
        return ( lhs->base == 0 && rhs->base == 0 ) || sameType(lhs->base, rhs->base);
    case Type::Record:
        return false;
    default:
        return lhs->form < BasicType::Max;
    }
}

bool Validator2::matchFormals(const DeclList& a, const DeclList& b) const
{
    if( a.size() != b.size() )
        return false;
    for( int i = 0; i < a.size(); i++ )
    {
        if( a[i]->varParam != b[i]->varParam || !sameType(a[i]->type, b[i]->type) )
            return false;
    }
    return true;
}

bool Validator2::procCompat(Type* procType, Declaration* proc) const
{
    if( ( procType->form == Type::Proc ) != ( proc->kind == Declaration::Procedure ) )
        return false;
    return matchFormals(procType->subs, proc->getParams()) && sameType(procType->base, proc->type);
}

bool Validator2::assigCompat(Type* lhs, Expression* rhs) const
{
    Type* l = deref(lhs);
    Type* r = typeOf(rhs);
    if( l == 0 || r == 0 )
        return false;
    if( l->form == BasicType::Undefined || r->form == BasicType::Undefined )
        return true; // already reported
    if( rhs->kind == Expression::DeclRef )
    {
        Declaration* d = rhs->val.value<Declaration*>();
        if( d->kind == Declaration::Procedure || d->kind == Declaration::Process )
            return ( l->form == Type::Proc || l->form == Type::Process ) && procCompat(l, d);
        if( d->kind == Declaration::Builtin )
            return false;
    }
    if( r->form == BasicType::Nil )
        return l->isReference() || l->form == Type::Proc || l->form == Type::Process;
    if( l->form == BasicType::REAL && r->form == BasicType::INTEGER )
        return true;
    if( l->form == Type::Array && r->form == Type::Array && l->expr && r->expr == 0 && rhs->kind != Expression::Constructor )
        return false;
    return sameType(l, r);
}

bool Validator2::paramCompat(Declaration* formal, Expression* actual) const
{
    if( !formal->varParam )
        return assigCompat(formal->type, actual);
    Type* f = deref(formal->type);
    Type* a = typeOf(actual);
    if( f && a && f->form == Type::Array && f->expr == 0 && a->form == Type::Array )
        return sameType(f->base, a->base);
    return sameType(f, a);
}

void Validator2::Body(Statement* s)
{
    StatSeq(s);
}

void Validator2::StatSeq(Statement* s)
{
    while( s )
        s = Statement_(s);
}

Statement* Validator2::Statement_(Statement* s)
{
    switch( s->kind )
    {
    case Statement::Assig:
        assig(s);
        break;
    case Statement::Call:
        call(s);
        break;
    case Statement::Start:
        start(s);
        break;
    case Statement::If:
        return IfStat(s);
    case Statement::While:
        WhileStat(s);
        break;
    case Statement::ForAssig:
        return ForStat(s);
    case Statement::Loop:
        LoopStat(s);
        break;
    case Statement::Exit:
        ExitStat(s);
        break;
    case Statement::Return:
        ReturnStat(s);
        break;
    case Statement::Par:
        ParStat(s);
        break;
    case Statement::With:
        WithStat(s);
        break;
    case Statement::End:
        break;
    default:
        error(s->pos, "invalid statement");
        break;
    }
    return s->getNext();
}

void Validator2::assig(Statement* s)
{
    if( !Expr(s->lhs) | !Expr(s->rhs) )
        return;
    if( s->lhs->kind == Expression::DeclRef &&
            s->lhs->val.value<Declaration*>()->kind == Declaration::EnvDecl )
    {
        error(s->pos, "environment variables can only be changed by WITH");
        return;
    }
    if( !s->lhs->isLvalue() )
    {
        error(s->pos, "cannot assign to lhs (not a variable)");
        return;
    }
    if( !assigCompat(s->lhs->type, s->rhs) )
        error(s->pos, "rhs is not assignment compatible with lhs");
}

void Validator2::call(Statement* s)
{
    Expression* e = s->lhs;
    if( e && e->kind != Expression::Call )
    {
        // parameterless call without parens
        Expression* c = new Expression(Expression::Call, e->pos);
        c->lhs = e;
        s->lhs = e = c;
    }
    if( !Expr(e) )
        return;
    Type* t = typeOf(e);
    if( t && t->form != BasicType::NoType )
        error(s->pos, "the result of a function call cannot be ignored");
}

void Validator2::start(Statement* s)
{
    Expression* e = new Expression(Expression::Start, s->pos);
    e->lhs = s->lhs;
    s->lhs = e;
    Expr(e);
}

Statement* Validator2::IfStat(Statement* s)
{
    while( s && ( s->kind == Statement::If || s->kind == Statement::Elsif || s->kind == Statement::Else ) )
    {
        if( s->kind != Statement::Else && Expr(s->rhs) && !is(s->rhs, BasicType::BOOLEAN) )
            error(s->rhs->pos, "expecting a boolean condition");
        StatSeq(s->body);
        s = s->getNext();
        if( s && s->kind == Statement::If )
            break;
    }
    return s;
}

void Validator2::WhileStat(Statement* s)
{
    if( Expr(s->rhs) && !is(s->rhs, BasicType::BOOLEAN) )
        error(s->rhs->pos, "expecting a boolean condition");
    StatSeq(s->body);
}

Statement* Validator2::ForStat(Statement* s)
{
    Statement* toby = s->getNext();
    Q_ASSERT( toby && toby->kind == Statement::ForToBy );
    if( Expr(s->lhs) )
    {
        if( !s->lhs->isLvalue() || s->lhs->kind != Expression::DeclRef )
            error(s->lhs->pos, "the control variable must be a variable");
        else if( !isInt(s->lhs) )
            error(s->lhs->pos, "the control variable must be an INTEGER");
    }
    if( Expr(s->rhs) && !isInt(s->rhs) )
        error(s->rhs->pos, "expecting an INTEGER");
    if( Expr(toby->lhs) && !isInt(toby->lhs) )
        error(toby->lhs->pos, "expecting an INTEGER");
    if( toby->rhs && ConstExpr(toby->rhs) )
    {
        if( !isInt(toby->rhs) || toby->rhs->val.toLongLong() == 0 )
            error(toby->rhs->pos, "BY expects a non-zero INTEGER constant");
    }
    StatSeq(s->body);
    return toby->getNext();
}

void Validator2::LoopStat(Statement* s)
{
    loopDepth.back()++;
    StatSeq(s->body);
    loopDepth.back()--;
}

void Validator2::ExitStat(Statement* s)
{
    if( loopDepth.back() == 0 )
        error(s->pos, "EXIT is only allowed in a LOOP");
}

void Validator2::ReturnStat(Statement* s)
{
    hasReturn = true;
    Declaration* proc = scopeStack.back();
    if( !Expr(s->rhs) )
        return;
    if( proc->kind != Declaration::Procedure || deref(proc->type)->form == BasicType::NoType )
        error(s->pos, "only function procedures can return a value");
    else if( !assigCompat(proc->type, s->rhs) )
        error(s->rhs->pos, "return value is not compatible with the result type");
}

void Validator2::ParStat(Statement* s)
{
    requireProcess(s->pos, "PAR");
    Statement* branch = s->body;
    while( branch )
    {
        // a branch is a child process; EXIT cannot leave it
        loopDepth.push_back(0);
        StatSeq(branch->body);
        loopDepth.pop_back();
        branch = branch->getNext();
    }
    if( s->rhs && Expr(s->rhs) && !isInt(s->rhs) && !is(s->rhs, Type::Signal) )
        error(s->rhs->pos, "UNTIL expects an INTEGER duration or a signal");
}

void Validator2::WithStat(Statement* s)
{
    Expression* name = s->lhs;
    Expression* value = s->rhs;
    QList<Declaration*> bound;
    while( name && value )
    {
        const Qualident q = name->val.value<Qualident>();
        Declaration* d = find(q.second);
        if( d == 0 || d->kind != Declaration::EnvDecl )
            error(name->pos, QString("'%1' is not an environment variable").arg(q.second.constData()));
        else
        {
            if( bound.contains(d) )
                error(name->pos, "environment variable is bound twice");
            bound << d;
            markRef(d, name->pos);
            name->kind = Expression::DeclRef;
            name->val = QVariant::fromValue(d);
            name->type = d->type;
        }
        if( Expr(value) && d && d->kind == Declaration::EnvDecl && !assigCompat(d->type, value) )
            error(value->pos, "value is not compatible with the environment variable");
        name = name->next;
        value = value->next;
    }
    StatSeq(s->body);
}

bool Validator2::ConstExpr(Expression* e)
{
    if( !Expr(e) )
        return false;
    if( !e->isConst() || !e->val.isValid() )
    {
        error(e->pos, "expecting a constant expression");
        return false;
    }
    return true;
}

bool Validator2::Expr(Expression* e)
{
    if( e == 0 )
        return false;
    switch( e->kind )
    {
    case Expression::Eq:
    case Expression::Neq:
    case Expression::Lt:
    case Expression::Leq:
    case Expression::Gt:
    case Expression::Geq:
        return relation(e);
    case Expression::Plus:
    case Expression::Minus:
    case Expression::Not:
        return unaryOp(e);
    case Expression::Add:
    case Expression::Sub:
    case Expression::Mul:
    case Expression::Fdiv:
    case Expression::Div:
    case Expression::Mod:
        return arithOp(e);
    case Expression::Or:
    case Expression::And:
        return logicOp(e);
    case Expression::NameRef:
        return nameRef(e);
    case Expression::Select:
        return select(e);
    case Expression::Index:
        return index(e);
    case Expression::Call:
        return call(e);
    case Expression::Start:
        return start(e);
    case Expression::Constructor:
        return constructor(e);
    case Expression::Literal:
    case Expression::PhraseLit:
    case Expression::ConstVal:
    case Expression::DeclRef:
        return e->type != 0;
    default:
        error(e->pos, "invalid expression");
        return false;
    }
}

bool Validator2::relation(Expression* e)
{
    if( !Expr(e->lhs) | !Expr(e->rhs) )
        return false;
    e->type = mdl->getType(BasicType::BOOLEAN);
    Type* l = typeOf(e->lhs);
    Type* r = typeOf(e->rhs);
    if( l == 0 || r == 0 )
    {
        error(e->pos, "operand has no type");
        return false;
    }
    const bool num = l->isNumber() && r->isNumber();
    const bool str = l->form == BasicType::STRING && r->form == BasicType::STRING;
    if( e->kind == Expression::Eq || e->kind == Expression::Neq )
    {
        if( l->form == BasicType::PHRASE || r->form == BasicType::PHRASE )
        {
            error(e->pos, "phrases cannot be compared");
            return false;
        }
        if( !num && !str && !assigCompat(l, e->rhs) && !assigCompat(r, e->lhs) )
        {
            error(e->pos, "operands cannot be compared");
            return false;
        }
    }else if( !num && !str )
    {
        error(e->pos, "ordering requires numbers or strings");
        return false;
    }
    if( e->lhs->isConst() && e->rhs->isConst() && e->lhs->val.isValid() && e->rhs->val.isValid() &&
            ( num || str ) )
    {
        int c;
        if( str )
            c = e->lhs->val.toByteArray() < e->rhs->val.toByteArray() ? -1 :
                e->lhs->val.toByteArray() == e->rhs->val.toByteArray() ? 0 : 1;
        else
        {
            const double a = e->lhs->val.toDouble(), b = e->rhs->val.toDouble();
            c = a < b ? -1 : a == b ? 0 : 1;
        }
        switch( e->kind )
        {
        case Expression::Eq: e->val = c == 0; break;
        case Expression::Neq: e->val = c != 0; break;
        case Expression::Lt: e->val = c < 0; break;
        case Expression::Leq: e->val = c <= 0; break;
        case Expression::Gt: e->val = c > 0; break;
        default: e->val = c >= 0; break;
        }
    }
    return true;
}

bool Validator2::unaryOp(Expression* e)
{
    if( !Expr(e->lhs) )
        return false;
    e->type = e->lhs->type;
    if( e->kind == Expression::Not )
    {
        if( !is(e->lhs, BasicType::BOOLEAN) )
        {
            error(e->pos, "~ expects a BOOLEAN");
            return false;
        }
        if( e->lhs->isConst() && e->lhs->val.isValid() )
            e->val = !e->lhs->val.toBool();
        return true;
    }
    if( !isNum(e->lhs) )
    {
        error(e->pos, "unary + and - expect a number");
        return false;
    }
    e->duration = e->lhs->duration;
    if( e->lhs->isConst() && e->lhs->val.isValid() )
    {
        if( e->kind == Expression::Plus )
            e->val = e->lhs->val;
        else if( isInt(e->lhs) )
            e->val = -e->lhs->val.toLongLong();
        else
            e->val = -e->lhs->val.toDouble();
    }
    return true;
}

bool Validator2::arithOp(Expression* e)
{
    if( !Expr(e->lhs) | !Expr(e->rhs) )
        return false;
    Type* l = typeOf(e->lhs);
    Type* r = typeOf(e->rhs);
    if( l == 0 || r == 0 )
        return false;
    const bool cv = e->lhs->val.isValid() && e->rhs->val.isValid() && e->lhs->isConst() && e->rhs->isConst();
    if( l->form == BasicType::PHRASE || r->form == BasicType::PHRASE )
    {
        if( ( e->kind == Expression::Add && l->form == r->form ) ||
                ( e->kind == Expression::Mul && l->form == BasicType::PHRASE && r->form == BasicType::INTEGER ) )
        {
            e->type = l;
            return true;
        }
        error(e->pos, "phrases support + with a phrase and * with an INTEGER");
        return false;
    }
    if( l->form == BasicType::STRING && r->form == BasicType::STRING && e->kind == Expression::Add )
    {
        e->type = l;
        if( cv )
            e->val = e->lhs->val.toByteArray() + e->rhs->val.toByteArray();
        return true;
    }
    if( !l->isNumber() || !r->isNumber() )
    {
        error(e->pos, "arithmetic operators expect numbers");
        return false;
    }
    const bool ints = l->form == BasicType::INTEGER && r->form == BasicType::INTEGER;
    if( ( e->kind == Expression::Div || e->kind == Expression::Mod ) && !ints )
    {
        error(e->pos, "DIV and MOD expect INTEGER operands");
        return false;
    }
    if( e->kind == Expression::Fdiv || !ints )
        e->type = mdl->getType(BasicType::REAL);
    else
        e->type = mdl->getType(BasicType::INTEGER);
    e->duration = e->lhs->duration || e->rhs->duration;
    if( !cv )
        return true;
    if( e->type->form == BasicType::INTEGER )
    {
        const qint64 a = e->lhs->val.toLongLong(), b = e->rhs->val.toLongLong();
        if( ( e->kind == Expression::Div || e->kind == Expression::Mod ) && b == 0 )
        {
            error(e->pos, "division by zero");
            return false;
        }
        switch( e->kind )
        {
        case Expression::Add: e->val = a + b; break;
        case Expression::Sub: e->val = a - b; break;
        case Expression::Mul: e->val = a * b; break;
        case Expression::Div:
            {
                // Oberon: floor division, MOD is non-negative for positive b
                qint64 q = a / b;
                if( ( a % b != 0 ) && ( ( a < 0 ) != ( b < 0 ) ) )
                    q--;
                e->val = q;
            }
            break;
        default:
            {
                qint64 m = a % b;
                if( m != 0 && ( ( m < 0 ) != ( b < 0 ) ) )
                    m += b;
                e->val = m;
            }
            break;
        }
    }else
    {
        const double a = e->lhs->val.toDouble(), b = e->rhs->val.toDouble();
        switch( e->kind )
        {
        case Expression::Add: e->val = a + b; break;
        case Expression::Sub: e->val = a - b; break;
        case Expression::Mul: e->val = a * b; break;
        default: e->val = a / b; break;
        }
    }
    return true;
}

bool Validator2::logicOp(Expression* e)
{
    if( !Expr(e->lhs) | !Expr(e->rhs) )
        return false;
    if( e->kind == Expression::And && is(e->lhs, BasicType::PHRASE) && is(e->rhs, BasicType::PHRASE) )
    {
        e->type = e->lhs->type;
        return true;
    }
    if( !is(e->lhs, BasicType::BOOLEAN) || !is(e->rhs, BasicType::BOOLEAN) )
    {
        error(e->pos, e->kind == Expression::And ? "& expects BOOLEAN or PHRASE operands" : "OR expects BOOLEAN operands");
        return false;
    }
    e->type = mdl->getType(BasicType::BOOLEAN);
    if( e->lhs->isConst() && e->rhs->isConst() && e->lhs->val.isValid() && e->rhs->val.isValid() )
        e->val = e->kind == Expression::And ? e->lhs->val.toBool() && e->rhs->val.toBool() :
                                              e->lhs->val.toBool() || e->rhs->val.toBool();
    return true;
}

bool Validator2::nameRef(Expression* e)
{
    const Qualident q = e->val.value<Qualident>();
    if( !q.first.isEmpty() )
    {
        Declaration* d = find(q.first);
        if( d && d->kind != Declaration::Import )
        {
            // r.f was parsed as qualident
            Expression* lhs = new Expression(Expression::NameRef, e->pos);
            lhs->val = QVariant::fromValue(Qualident(QByteArray(),q.first));
            lhs->needsLval = e->needsLval;
            e->kind = Expression::Select;
            e->lhs = lhs;
            e->val = QVariant::fromValue(q.second);
            e->pos = RowCol(e->pos.d_row, e->pos.d_col + q.first.size() + 1);
            return select(e);
        }
    }
    ResolvedQ r = find(q, e->pos);
    if( r.second == 0 )
        return false;
    Declaration* d = r.second;
    switch( d->kind )
    {
    case Declaration::Import:
    case Declaration::Module:
        error(e->pos, "a module cannot be used in an expression");
        return false;
    case Declaration::TypeDecl:
        error(e->pos, "a type cannot be used in an expression");
        return false;
    case Declaration::ConstDecl:
        if( r.first == 0 )
            decl(d);
        e->kind = Expression::ConstVal;
        e->val = d->data;
        e->type = d->type;
        e->duration = d->expr ? d->expr->duration : false;
        return d->data.isValid();
    default:
        break;
    }
    if( r.first == 0 )
        decl(d); // imported declarations are validated with their module
    e->kind = Expression::DeclRef;
    e->val = QVariant::fromValue(d);
    e->type = d->type;
    return true;
}

bool Validator2::select(Expression* e)
{
    if( !Expr(e->lhs) )
        return false;
    Type* t = typeOf(e->lhs);
    const QByteArray name = e->val.toByteArray();
    if( t->form != Type::Record )
    {
        error(e->pos, "only records have fields");
        return false;
    }
    Declaration* f = t->find(name);
    if( f == 0 )
    {
        error(e->pos, QString("record has no field '%1'").arg(name.constData()));
        return false;
    }
    markRef(f, e->pos);
    e->val = QVariant::fromValue(f);
    e->type = f->type;
    return true;
}

bool Validator2::index(Expression* e)
{
    if( !Expr(e->lhs) | !Expr(e->rhs) )
        return false;
    Type* t = typeOf(e->lhs);
    if( t->form != Type::Array )
    {
        error(e->pos, "only arrays can be indexed");
        return false;
    }
    if( !isInt(e->rhs) )
    {
        error(e->rhs->pos, "index must be an INTEGER");
        return false;
    }
    if( t->expr && e->rhs->isConst() && e->rhs->val.isValid() && t->expr->val.isValid() &&
            ( e->rhs->val.toLongLong() < 0 || e->rhs->val.toLongLong() >= t->expr->val.toLongLong() ) )
        error(e->rhs->pos, "index out of range");
    e->type = t->base;
    return true;
}

bool Validator2::args(Expression* call, const DeclList& formals, const QString& what)
{
    ExpList actuals;
    for( Expression* a = call->rhs; a; a = a->next )
        actuals << a;
    if( actuals.size() != formals.size() )
    {
        error(call->pos, QString("%1 expects %2 arguments").arg(what).arg(formals.size()));
        return false;
    }
    bool res = true;
    for( int i = 0; i < actuals.size(); i++ )
    {
        if( formals[i]->varParam )
            actuals[i]->needsLval = true;
        if( !Expr(actuals[i]) )
        {
            res = false;
            continue;
        }
        if( formals[i]->varParam && !actuals[i]->isLvalue() )
        {
            error(actuals[i]->pos, "VAR parameter requires a variable");
            res = false;
        }else if( !paramCompat(formals[i], actuals[i]) )
        {
            error(actuals[i]->pos, QString("argument %1 is not compatible with the formal parameter").arg(i+1));
            res = false;
        }
    }
    return res;
}

bool Validator2::call(Expression* e)
{
    if( !Expr(e->lhs) )
        return false;
    Declaration* d = e->lhs->kind == Expression::DeclRef ? e->lhs->val.value<Declaration*>() : 0;
    if( d && d->kind == Declaration::Builtin )
        return builtin(e, d->id);
    if( d && ( d->kind == Declaration::Procedure || d->kind == Declaration::Process ) )
    {
        e->type = d->kind == Declaration::Process ? mdl->getType(BasicType::NoType) : d->type;
        if( d->kind == Declaration::Process && !e->needsLval )
            requireProcess(e->pos, "a process call");
        return args(e, d->getParams(), QString("'%1'").arg(d->name.constData()));
    }
    Type* t = typeOf(e->lhs);
    if( t == 0 || ( t->form != Type::Proc && t->form != Type::Process ) )
    {
        error(e->pos, "this is not a procedure or process");
        return false;
    }
    e->type = t->form == Type::Process ? mdl->getType(BasicType::NoType) : t->base;
    if( e->type == 0 )
        e->type = mdl->getType(BasicType::NoType);
    if( t->form == Type::Process && !e->needsLval )
        requireProcess(e->pos, "a process call");
    return args(e, t->subs, "the call");
}

bool Validator2::start(Expression* e)
{
    requireProcess(e->pos, "START");
    e->type = mdl->getType(BasicType::TASK);
    Expression* c = e->lhs;
    if( c && c->kind != Expression::Call )
    {
        c = new Expression(Expression::Call, c->pos);
        c->lhs = e->lhs;
        e->lhs = c;
    }
    if( c == 0 )
        return false;
    c->needsLval = true; // marks the call as started, not called
    if( !Expr(c->lhs) )
        return false;
    Declaration* d = c->lhs->kind == Expression::DeclRef ? c->lhs->val.value<Declaration*>() : 0;
    Type* t = typeOf(c->lhs);
    const bool isProc = ( d && d->kind == Declaration::Process ) ||
            ( d && d->kind == Declaration::Builtin && Builtin::isProcess(d->id) ) ||
            ( ( d == 0 || d->kind != Declaration::Procedure ) && t && t->form == Type::Process );
    if( !isProc )
    {
        error(c->pos, "START expects a process");
        return false;
    }
    return call(c);
}

bool Validator2::constructor(Expression* e)
{
    Type* t = 0;
    bool res = true;
    Expression* elem = e->rhs;
    int n = 0;
    while( elem )
    {
        if( !Expr(elem) )
            res = false;
        else if( t == 0 )
            t = elem->type;
        else if( !sameType(t, elem->type) )
        {
            if( isNum(elem) && deref(t)->isNumber() )
                t = mdl->getType(BasicType::REAL);
            else
            {
                error(elem->pos, "array elements must have the same type");
                res = false;
            }
        }
        elem = elem->next;
        n++;
    }
    if( n == 0 )
    {
        error(e->pos, "empty array constructor");
        return false;
    }
    if( deref(t) == mdl->getType(BasicType::INTEGER) )
        e->type = mdl->getIntArray();
    else
    {
        // anonymous array type is owned by a helper of the module
        Type* at = mdl->newType(Type::Array);
        at->base = t;
        at->anonymous = true;
        at->validated = true;
        Declaration* h = new Declaration();
        h->kind = Declaration::Helper;
        h->type = at;
        h->ownstype = true;
        h->outer = module;
        h->next = module->next;
        module->next = h;
        e->type = at;
    }
    return res;
}

bool Validator2::builtin(Expression* e, quint8 id)
{
    ExpList a;
    Expression* arg = e->rhs;
    while( arg )
    {
        a << arg;
        arg = arg->next;
    }
    if( id == Builtin::INC || id == Builtin::DEC || id == Builtin::NEW || id == Builtin::AWAIT )
    {
        for( int i = 0; i < a.size(); i++ )
            if( i == 0 || id == Builtin::AWAIT )
                a[i]->needsLval = true;
    }
    bool ok = true;
    for( int i = 0; i < a.size(); i++ )
        if( !Expr(a[i]) )
            ok = false;
    if( !ok )
        return false;

    const QString name = Builtin::name[id];
    int min = 1, max = 1;
    switch( id )
    {
    case Builtin::NOW:
    case Builtin::MIDIIN:
    case Builtin::RATE:
        min = max = 0;
        break;
    case Builtin::MAX:
    case Builtin::MIN:
    case Builtin::CC:
        min = max = 2;
        break;
    case Builtin::INC:
    case Builtin::DEC:
    case Builtin::EMIT:
    case Builtin::AWAIT:
    case Builtin::NEW:
        max = 2;
        break;
    case Builtin::NOTE:
        min = 2; max = 3;
        break;
    case Builtin::HIRE:
        min = 1; max = 2;
        break;
    case Builtin::MKPHRASE:
        max = 2;
        break;
    }
    if( ( id == Builtin::PEDAL || id == Builtin::SOFT ) && a.size() != 1 )
    {
        error(e->pos, QString("%1 expects a BOOLEAN argument").arg(name));
        return false;
    }
    if( a.size() < min || a.size() > max )
    {
        if( min == max )
            error(e->pos, QString("%1 expects %2 arguments").arg(name).arg(min));
        else
            error(e->pos, QString("%1 expects %2 to %3 arguments").arg(name).arg(min).arg(max));
        return false;
    }
    if( Builtin::isProcess(id) && !e->needsLval )
        requireProcess(e->pos, Builtin::name[id]);

    Type* intType = mdl->getType(BasicType::INTEGER);
    e->type = mdl->getType(BasicType::NoType);
    const bool cv = !a.isEmpty() && a.first()->isConst() && a.first()->val.isValid();
    switch( id )
    {
    case Builtin::ABS:
        if( !isNum(a[0]) )
            break;
        e->type = a[0]->type;
        if( cv )
            e->val = isInt(a[0]) ? QVariant(qAbs(a[0]->val.toLongLong())) : QVariant(qAbs(a[0]->val.toDouble()));
        return true;
    case Builtin::MAX:
    case Builtin::MIN:
        if( !isNum(a[0]) || !isNum(a[1]) )
            break;
        e->type = isInt(a[0]) && isInt(a[1]) ? intType : mdl->getType(BasicType::REAL);
        if( cv && a[1]->isConst() && a[1]->val.isValid() )
        {
            const bool first = id == Builtin::MAX ? a[0]->val.toDouble() >= a[1]->val.toDouble() :
                                                    a[0]->val.toDouble() <= a[1]->val.toDouble();
            e->val = first ? a[0]->val : a[1]->val;
            if( e->type != intType )
                e->val = e->val.toDouble();
        }
        return true;
    case Builtin::ODD:
        if( !isInt(a[0]) )
            break;
        e->type = mdl->getType(BasicType::BOOLEAN);
        if( cv )
            e->val = ( a[0]->val.toLongLong() & 1 ) != 0;
        return true;
    case Builtin::FLOOR:
        if( !isNum(a[0]) )
            break;
        e->type = intType;
        if( cv )
            e->val = (qint64)::floor(a[0]->val.toDouble());
        return true;
    case Builtin::ROUND:
        if( !isNum(a[0]) )
            break;
        e->type = intType;
        if( cv )
            e->val = (qint64)::floor(a[0]->val.toDouble() + 0.5);
        return true;
    case Builtin::FLT:
        if( !isInt(a[0]) )
            break;
        e->type = mdl->getType(BasicType::REAL);
        if( cv )
            e->val = a[0]->val.toDouble();
        return true;
    case Builtin::SQRT:
    case Builtin::LN:
    case Builtin::EXP:
    case Builtin::SIN:
    case Builtin::COS:
        if( !isNum(a[0]) )
            break;
        e->type = mdl->getType(BasicType::REAL);
        if( cv )
        {
            const double x = a[0]->val.toDouble();
            switch( id )
            {
            case Builtin::SQRT: e->val = ::sqrt(x); break;
            case Builtin::LN: e->val = ::log(x); break;
            case Builtin::EXP: e->val = ::exp(x); break;
            case Builtin::SIN: e->val = ::sin(x); break;
            default: e->val = ::cos(x); break;
            }
        }
        return true;
    case Builtin::LEN:
        if( !is(a[0], Type::Array) )
            break;
        e->type = intType;
        if( typeOf(a[0])->expr && typeOf(a[0])->expr->val.isValid() )
            e->val = typeOf(a[0])->expr->val;
        else if( a[0]->kind == Expression::Constructor && a[0]->isConst() )
        {
            qint64 n = 0;
            for( Expression* x = a[0]->rhs; x; x = x->next )
                n++;
            e->val = n;
        }
        return true;
    case Builtin::NOW:
        e->type = intType;
        return true;
    case Builtin::SECONDS:
        if( !isNum(a[0]) )
            break;
        e->type = intType;
        return true;
    case Builtin::RAND:
        if( !isInt(a[0]) )
            break;
        e->type = intType;
        return true;
    case Builtin::PITCHES:
        if( !is(a[0], BasicType::PHRASE) )
            break;
        e->type = mdl->getIntArray();
        return true;
    case Builtin::LENGTH:
        if( !is(a[0], BasicType::PHRASE) )
            break;
        e->type = intType;
        return true;
    case Builtin::NOTES:
        if( !is(a[0], BasicType::PHRASE) )
            break;
        e->type = mdl->getToneArray();
        return true;
    case Builtin::READMIDI:
        if( !is(a[0], BasicType::STRING) )
            break;
        e->type = mdl->getPhraseArray();
        return true;
    case Builtin::HIRE:
        {
            if( !( is(a[0], BasicType::STRING) || is(a[0], BasicType::INTEGER) ) ||
                    ( a.size() == 2 && !is(a[1], BasicType::STRING) ) )
                break;
            e->type = mdl->getVoice();
            return true;
        }
    case Builtin::MIDIIN:
        e->type = mdl->getIntSignal();
        return true;
    case Builtin::RATE:
        e->type = intType;
        return true;
    case Builtin::MKPHRASE:
        if( !is(a[0], Type::Array) || deref(typeOf(a[0])->base) != mdl->getTone() ||
                ( a.size() == 2 && !isInt(a[1]) ) )
            break;
        e->type = mdl->getType(BasicType::PHRASE);
        return true;
    case Builtin::ASSERT:
        if( !is(a[0], BasicType::BOOLEAN) )
            break;
        return true;
    case Builtin::INC:
    case Builtin::DEC:
        if( !a[0]->isLvalue() )
        {
            error(a[0]->pos, QString("%1 requires a variable").arg(name));
            return false;
        }
        if( !isInt(a[0]) || ( a.size() == 2 && !isInt(a[1]) ) )
            break;
        return true;
    case Builtin::NEW:
        {
            if( !a[0]->isLvalue() )
            {
                error(a[0]->pos, "NEW requires a variable");
                return false;
            }
            Type* t = typeOf(a[0]);
            if( t->form == Type::Record && a.size() == 1 )
                return true;
            if( t->form == Type::Array && t->expr == 0 && a.size() == 2 && isInt(a[1]) )
                return true;
            if( t->form == Type::Array && t->expr != 0 && a.size() == 1 )
                return true;
            error(e->pos, "NEW expects a record, a fixed array, or an open array and a length");
            return false;
        }
    case Builtin::NOTE:
    case Builtin::CC:
        for( int i = 0; i < a.size(); i++ )
            if( !isInt(a[i]) )
            {
                error(a[i]->pos, QString("%1 expects INTEGER arguments").arg(name));
                return false;
            }
        return true;
    case Builtin::PEDAL:
    case Builtin::SOFT:
        if( !is(a[0], BasicType::BOOLEAN) )
        {
            error(a[0]->pos, QString("%1 expects a BOOLEAN argument").arg(name));
            return false;
        }
        return true;
    case Builtin::PATCH:
    case Builtin::BEND:
    case Builtin::WAIT:
        if( !isInt(a[0]) )
            break;
        return true;
    case Builtin::TEMPO:
        if( !isNum(a[0]) )
            break;
        return true;
    case Builtin::PRINT:
        if( !is(a[0], BasicType::STRING) && !isNum(a[0]) && !is(a[0], BasicType::BOOLEAN) )
            break;
        return true;
    case Builtin::KILL:
        if( !is(a[0], BasicType::TASK) )
            break;
        return true;
    case Builtin::PLAY:
        if( !is(a[0], BasicType::PHRASE) )
            break;
        return true;
    case Builtin::EMIT:
    case Builtin::AWAIT:
        {
            Type* t = typeOf(a[0]);
            if( t->form != Type::Signal )
                break;
            if( a.size() == 1 )
                return true;
            if( t->base == 0 )
            {
                error(a[1]->pos, "signal carries no value");
                return false;
            }
            if( id == Builtin::EMIT && !assigCompat(t->base, a[1]) )
            {
                error(a[1]->pos, "value is not compatible with the signal type");
                return false;
            }
            if( id == Builtin::AWAIT && ( !a[1]->isLvalue() || !sameType(t->base, a[1]->type) ) )
            {
                error(a[1]->pos, "AWAIT expects a variable of the signal type");
                return false;
            }
            return true;
        }
    default:
        break;
    }
    error(e->pos, QString("invalid arguments for %1").arg(name));
    return false;
}

void Validator2::markDecl(Declaration* d, int kind)
{
    if( first == 0 || d->pos.d_row == 0 )
        return;
    Symbol* s = new Symbol();
    s->kind = kind;
    s->decl = d;
    s->pos = d->pos;
    s->len = d->name.size();
    xref[d].append(s);
    last->next = s;
    last = s;
}

Symbol* Validator2::markRef(Declaration* d, const RowCol& pos)
{
    if( first == 0 || pos.d_row == 0 )
        return 0;
    Symbol* s = new Symbol();
    s->kind = Symbol::DeclRef;
    s->decl = d;
    s->pos = pos;
    s->len = d->name.size();
    xref[d].append(s);
    last->next = s;
    last = s;
    return s;
}
