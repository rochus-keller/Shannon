/*
*  Copyright (C) 2025 Rochus Keller (me@rochus-keller.ch)
*
*  This file is part of the Kanon algorithmic composition language project.
*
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

#include "KanAst.h"
#include "KanToken.h"
using namespace Kan;

Declaration* AstModel::globalScope = 0;
Type* AstModel::types[BasicType::Max] = {0};
Type* AstModel::intArray = 0;
Type* AstModel::tone = 0;
Type* AstModel::toneArray = 0;
Type* AstModel::voice = 0;
Type* AstModel::phraseArray = 0;
Type* AstModel::intSignal = 0;

const char* BasicType::name[] = {
    "Undefined", "NoType", "Nil", "BOOLEAN", "INTEGER", "REAL", "STRING", "PHRASE", "TASK"
};

const char* Builtin::name[] = {
    "ABS", "COS", "EXP", "FLOOR", "FLT", "HIRE", "LEN", "LENGTH", "LN", "MAX", "MIDIIN", "MIN", "MKPHRASE", "NOTES",
    "NOW", "ODD", "PITCHES", "RAND", "RATE", "READMIDI", "ROUND", "SECONDS", "SIN", "SQRT",
    "ASSERT", "BEND", "CC", "DEC", "EMIT", "INC", "KILL", "NEW", "NOTE", "PRINT", "PATCH", "PEDAL", "SOFT", "TEMPO",
    "AWAIT", "PLAY", "WAIT"
};

const char* EnvVar::name[] = {
    "PART", "GATE", "LOUD", "STRETCH", "TRANSPOSE", "VNOISE", "TNOISE", "LNOISE", "RESTRIKE"
};

qint64 Ticks::fromNoteValue(quint32 num, quint32 den, int dots)
{
    if( den == 0 )
        return -1;
    qint64 v = qint64(PerWhole) * num;
    if( v % den != 0 )
        return -1;
    v /= den;
    qint64 add = v;
    for( int i = 0; i < dots; i++ )
    {
        if( add % 2 != 0 )
            return -1;
        add /= 2;
        v += add;
    }
    return v;
}

AstModel::AstModel():helper(0),helperId(0)
{
    if( globalScope == 0 )
    {
        // predeclared names are stored in upper case and found case-insensitively, see findDecl
        globalScope = new Declaration();
        globalScope->kind = Declaration::Scope;
        openScope(globalScope);
        types[BasicType::Undefined] = newType(BasicType::Undefined);
        types[BasicType::NoType] = newType(BasicType::NoType);
        types[BasicType::Nil] = newType(BasicType::Nil);
        for( int i = BasicType::BOOLEAN; i < BasicType::Max; i++ )
            types[i] = addType(BasicType::name[i], i);
        for( int i = 0; i < Builtin::Max; i++ )
            addBuiltin(Builtin::name[i], Builtin::Type(i));
        intArray = newType(Type::Array);
        intArray->base = types[BasicType::INTEGER];
        intArray->anonymous = true;
        tone = addType("TONE", Type::Record);
        tone->validated = true;
        const char* fields[] = { "t", "p", "d", "v" };
        for( int i = 0; i < 4; i++ )
        {
            Declaration* f = new Declaration();
            f->kind = Declaration::Field;
            f->name = Token::getSymbol(fields[i]);
            f->type = types[BasicType::INTEGER];
            f->visi = Declaration::Public;
            f->outer = tone->decl;
            f->validated = true;
            f->id = i;
            tone->subs << f;
        }
        toneArray = newType(Type::Array);
        toneArray->base = tone;
        toneArray->anonymous = true;
        toneArray->validated = true;
        voice = addType("VOICE", Type::Record);
        voice->validated = true;
        const char* vfields[] = { "name", "instrument", "font", "port", "chan", "patch", "bank" };
        for( int i = 0; i < 7; i++ )
        {
            Declaration* f = new Declaration();
            f->kind = Declaration::Field;
            f->name = Token::getSymbol(vfields[i]);
            f->type = types[i < 3 ? BasicType::STRING : BasicType::INTEGER];
            f->visi = Declaration::Public;
            f->outer = voice->decl;
            f->validated = true;
            f->id = i;
            voice->subs << f;
        }
        phraseArray = newType(Type::Array);
        phraseArray->base = types[BasicType::PHRASE];
        phraseArray->anonymous = true;
        phraseArray->validated = true;
        intSignal = newType(Type::Signal);
        intSignal->base = types[BasicType::INTEGER];
        intSignal->anonymous = true;
        intSignal->validated = true;
        addEnvVar(EnvVar::name[EnvVar::PART], EnvVar::PART, voice);
        addEnvVar(EnvVar::name[EnvVar::GATE], EnvVar::GATE, types[BasicType::REAL]);
        addEnvVar(EnvVar::name[EnvVar::LOUD], EnvVar::LOUD, types[BasicType::INTEGER]);
        addEnvVar(EnvVar::name[EnvVar::STRETCH], EnvVar::STRETCH, types[BasicType::REAL]);
        addEnvVar(EnvVar::name[EnvVar::TRANSPOSE], EnvVar::TRANSPOSE, types[BasicType::INTEGER]);
        addEnvVar(EnvVar::name[EnvVar::VNOISE], EnvVar::VNOISE, types[BasicType::REAL]);
        addEnvVar(EnvVar::name[EnvVar::TNOISE], EnvVar::TNOISE, types[BasicType::REAL]);
        addEnvVar(EnvVar::name[EnvVar::LNOISE], EnvVar::LNOISE, types[BasicType::REAL]);
        addEnvVar(EnvVar::name[EnvVar::RESTRIKE], EnvVar::RESTRIKE, types[BasicType::REAL]);
    }else
        openScope(globalScope);
}

AstModel::~AstModel()
{
    for( int i = 1; i < scopes.size(); i++ ) // start with 1, 0 is globalScope
        Declaration::deleteAll(scopes[i]);
    scopes.clear();
    Declaration::deleteAll( helper );
}

void AstModel::openScope(Declaration* scope)
{
    if( scope == 0 )
    {
        scope = new Declaration();
        scope->kind = Declaration::Scope;
    }
    scopes.push_back(scope);
}

Declaration* AstModel::closeScope(bool takeMembers)
{
    Declaration* res = 0;

    if( takeMembers )
    {
        res = scopes.back()->link;
        scopes.back()->link = 0;
        Declaration::deleteAll(scopes.back());
    }else if( scopes.back()->kind == Declaration::Module )
    {
        // append the helpers to the module so they have the same life span as the module
        Q_ASSERT(scopes.back()->next == 0);
        scopes.back()->next = helper;
        helper = 0;
        helperId = 0;
    }
    scopes.pop_back();
    return res;
}

Declaration* AstModel::addDecl(const QByteArray& name)
{
    Declaration* scope = scopes.back();

    Declaration* decl = new Declaration();
    decl->name = name;
    if( scope->kind != Declaration::Scope )
        decl->outer = scope;

    if( scope->link == 0 )
        scope->link = decl;
    else
    {
        Declaration* d = scope->link;
        while( d )
        {
            if( d->name.constData() == name.constData() )
            {
                delete decl;
                return 0; // duplicate
            }
            if( d->next )
                d = d->next;
            else
                break;
        }
        Q_ASSERT( d && d->next == 0 );
        d->next = decl;
        decl->inList = true;
    }
    return decl;
}

Declaration* AstModel::addHelper()
{
    Declaration* decl = new Declaration();
    decl->kind = Declaration::Helper;
    decl->next = helper;
    if( helper )
        helper->inList = true;
    helper = decl;
    decl->name = "$" + QByteArray::number(++helperId);
    decl->outer = getTopModule();
    return decl;
}

Declaration* AstModel::findDecl(const QByteArray& id, bool recursive) const
{
    for( int i = scopes.size() - 1; i >= 0; i-- )
    {
        const QByteArray name = i == 0 && scopes[i] == globalScope ? Token::getSymbol(id.toUpper()) : id;
        Declaration* cur = scopes[i]->link;
        while( cur != 0 )
        {
            if( cur->name.constData() == name.constData() )
                return cur;
            else
                cur = cur->getNext();
        }
        if( !recursive )
            return 0;
    }
    return 0;
}

Declaration* AstModel::findDecl(Declaration* import, const QByteArray& id) const
{
    if( import == 0 )
        return findDecl(id);
    Q_ASSERT(import && import->kind == Declaration::Import);
    Declaration* obj = import->link;
    while( obj != 0 && obj->name.constData() != id.constData() )
        obj = obj->getNext();
    return obj;
}

Declaration* AstModel::getTopScope() const
{
    for( int i = scopes.size() - 1; i >= 0; i-- )
    {
        Declaration* d = scopes[i];
        if( d->kind == Declaration::Module || d->kind == Declaration::Procedure || d->kind == Declaration::Process )
            return d;
    }
    return 0;
}

Declaration* AstModel::getTopModule() const
{
    for( int i = 0; i < scopes.size(); i++ )
        if( scopes[i]->kind == Declaration::Module )
            return scopes[i];
    return 0;
}

void AstModel::cleanupGlobals()
{
    if( globalScope )
    {
        Declaration::deleteAll(globalScope);
        globalScope = 0;
        for( int i = 0; i < BasicType::Max; i++ )
        {
            delete types[i];
            types[i] = 0;
        }
        delete intArray;
        intArray = 0;
        delete tone;
        tone = 0;
        delete toneArray;
        toneArray = 0;
    }
}

DeclList AstModel::toList(Declaration* d)
{
    if( d == 0 )
        return DeclList();
    Q_ASSERT( !d->inList ); // applies to the head
    DeclList res;
    while( d )
    {
        d->inList = 0;
        res << d;
        Declaration* old = d;
        d = d->next;
        old->next = 0;
    }
    return res;
}

Type* AstModel::newType(int form)
{
    Type* t = new Type();
    t->form = form;
    return t;
}

Type* AstModel::addType(const QByteArray& name, int form)
{
    Type* t = newType(form);
    Declaration* d = addDecl(Token::getSymbol(name));
    d->validated = true;
    d->kind = Declaration::TypeDecl;
    d->type = t;
    t->decl = d;
    return t;
}

void AstModel::addBuiltin(const QByteArray& name, Builtin::Type t)
{
    Declaration* d = addDecl(Token::getSymbol(name));
    d->kind = Declaration::Builtin;
    d->type = types[BasicType::NoType];
    d->id = t;
    d->validated = true;
}

void AstModel::addEnvVar(const QByteArray& name, EnvVar::Type e, Type* t)
{
    Declaration* d = addDecl(Token::getSymbol(name));
    d->kind = Declaration::EnvDecl;
    d->type = t;
    d->id = e;
    d->validated = true;
}

Declaration* Type::find(const QByteArray& name) const
{
    for( int i = 0; i < subs.size(); i++ )
        if( subs[i]->name.constData() == name.constData() )
            return subs[i];
    return 0;
}

Type::~Type()
{
    for( int i = 0; i < subs.size(); i++ )
        Declaration::deleteAll(subs[i]);
    if( expr )
        delete expr;
}

Declaration::~Declaration()
{
    if( link && kind != Declaration::Import ) // imports are just referenced, not owned
        Declaration::deleteAll(link);
    if( type && ownstype )
        delete type;
    Statement::deleteAll(body);
    if( expr )
        delete expr;
}

QList<Declaration*> Declaration::getParams() const
{
    QList<Declaration*> res;
    Declaration* d = link;
    while( d )
    {
        if( d->kind == Declaration::ParamDecl )
            res << d;
        d = d->next;
    }
    return res;
}

Declaration* Declaration::find(const QByteArray& name, bool recursive)
{
    Declaration* d = link;
    while( d )
    {
        if( d->name.constData() == name.constData() )
            return d;
        d = d->next;
    }
    if( recursive && outer )
        return outer->find(name);
    return 0;
}

Declaration* Declaration::getModule()
{
    if( kind == Module )
        return this;
    else if( outer )
        return outer->getModule();
    else
        return 0;
}

void Declaration::appendMember(Declaration* decl)
{
    if( link == 0 )
        link = decl;
    else
    {
        Declaration* d = link;
        while( d && d->next )
            d = d->next;
        Q_ASSERT( d && d->next == 0 );
        d->next = decl;
        decl->inList = true;
    }
}

RowCol Declaration::getEndPos() const
{
    Statement* s = body;
    while(s && s->kind != Statement::End )
        s = s->getNext();
    if( s )
        return s->pos;
    else
        return pos;
}

QByteArray Declaration::scopedName(bool withModule) const
{
    QByteArray res = name;
    Declaration* d = outer;
    while( d && ( d->kind != Declaration::Module || withModule ) )
    {
        res = d->name + "." + res;
        d = d->outer;
    }
    return res;
}

void Declaration::deleteAll(Declaration* d)
{
    if( d )
        Q_ASSERT( !d->inList );
    while( d )
    {
        Declaration* tmp = d->next;
        delete d;
        d = tmp;
    }
}

PhraseElem::~PhraseElem()
{
    if( sub )
        delete sub;
    PhraseElem* e = next;
    while( e )
    {
        // avoid deep recursion with long phrases
        PhraseElem* tmp = e->next;
        e->next = 0;
        delete e;
        e = tmp;
    }
}

void PhraseElem::append(PhraseElem* list, PhraseElem* elem)
{
    while( list && list->next )
        list = list->next;
    if( list )
        list->next = elem;
}

QList<PhraseElem*> PhraseElem::getList(PhraseElem* e)
{
    QList<PhraseElem*> res;
    while( e )
    {
        res << e;
        e = e->next;
    }
    return res;
}

bool Expression::isConst() const
{
    switch( kind )
    {
    case Literal:
    case PhraseLit:
    case ConstVal:
        return true;
    case Plus:
    case Minus:
    case Not:
        return lhs && lhs->isConst();
    case Eq: case Neq: case Lt: case Leq: case Gt: case Geq:
    case Add: case Sub: case Or:
    case Mul: case Fdiv: case Div: case Mod: case And:
        return lhs && lhs->isConst() && rhs && rhs->isConst();
    case Constructor:
        {
            Expression* e = rhs;
            while( e )
            {
                if( !e->isConst() )
                    return false;
                e = e->next;
            }
            return true;
        }
    case DeclRef:
        {
            Declaration* d = val.value<Declaration*>();
            return d && d->kind == Declaration::ConstDecl;
        }
    default:
        return false;
    }
}

bool Expression::isLvalue() const
{
    if( kind == DeclRef )
    {
        Declaration* d = val.value<Declaration*>();
        return d && d->isLvalue();
    }
    return kind == Select || kind == Index;
}

void Expression::appendRhs(Expression* e)
{
    if( rhs == 0 )
        rhs = e;
    else
        append(rhs,e);
}

int Expression::getCount(const Expression* list)
{
    int count = 0;
    while( list )
    {
        count++;
        list = list->next;
    }
    return count;
}

void Expression::append(Expression* list, Expression* elem)
{
    while( list && list->next )
        list = list->next;
    if( list )
    {
        Q_ASSERT(list->next == 0);
        list->next = elem;
    }
}

QList<Expression*> Expression::getList(Expression* e)
{
    QList<Expression*> res;
    while( e )
    {
        res << e;
        e = e->next;
    }
    return res;
}

Expression* Expression::createFromToken(quint16 tt, const RowCol& rc)
{
    Kind k = Invalid;
    switch( tt )
    {
    case Tok_Eq: k = Eq; break;
    case Tok_Hash: k = Neq; break;
    case Tok_Lt: k = Lt; break;
    case Tok_Leq: k = Leq; break;
    case Tok_Gt: k = Gt; break;
    case Tok_Geq: k = Geq; break;
    case Tok_Plus: k = Add; break;
    case Tok_Minus: k = Sub; break;
    case Tok_OR: k = Or; break;
    case Tok_Star: k = Mul; break;
    case Tok_Slash: k = Fdiv; break;
    case Tok_DIV: k = Div; break;
    case Tok_MOD: k = Mod; break;
    case Tok_Amp: k = And; break;
    case Tok_integer:
    case Tok_real:
        k = Literal;
        break;
    default:
        Q_ASSERT(false);
    }
    return new Expression(k,rc);
}

Expression::~Expression()
{
    if( lhs )
        delete lhs;
    if( rhs )
        delete rhs;
    if( next )
        delete next;
    if( kind == PhraseLit )
        delete val.value<PhraseElem*>();
}

Statement* Statement::getLast() const
{
    Statement* s = const_cast<Statement*>(this);
    while( s && s->next )
        s = s->next;
    return s;
}

void Statement::append(Statement* s)
{
    Q_ASSERT( s && !s->inList );
    Statement* last = getLast();
    last->next = s;
    s->inList = true;
}

void Statement::append(Statement* s, Statement*& last)
{
    Q_ASSERT( s && !s->inList );
    if( last == 0 )
        last = getLast();
    Q_ASSERT( last && last->next == 0 );
    last->next = s;
    s->inList = true;
    last = s->getLast();
}

Statement::~Statement()
{
    deleteAll(body);
    if( lhs )
        delete lhs;
    if( rhs )
        delete rhs;
}

void Statement::deleteAll(Statement* s)
{
    if( s )
        Q_ASSERT(!s->inList); // only apply deleteAll to head of list
    while( s )
    {
        Statement* tmp = s->next;
        s->inList = false;
        delete s;
        s = tmp;
    }
}

void Symbol::deleteAll(Symbol* s)
{
    Symbol* first = s;
    while( s )
    {
        Symbol* n = s->next;
        delete s;
        s = n;
        if( s == first )
            break;
    }
}
