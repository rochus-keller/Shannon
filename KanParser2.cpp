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
 
#include "KanParser2.h"
#include "KanLexer.h"
using namespace Kan;

static inline bool FIRST_Kanon(int tt) {
    return tt == Tok_MODULE;
}

static inline bool FIRST_number(int tt) {
    return tt == Tok_integer || tt == Tok_real;
}

static inline bool FIRST_qualident(int tt) {
    return tt == Tok_ident;
}

static inline bool FIRST_identdef(int tt) {
    return tt == Tok_ident;
}

static inline bool FIRST_ConstDeclaration(int tt) {
    return tt == Tok_ident;
}

static inline bool FIRST_ConstExpression(int tt) {
    switch(tt){
    case Tok_FALSE:
    case Tok_Lbrack:
    case Tok_Lpar:
    case Tok_Minus:
    case Tok_NIL:
    case Tok_Plus:
    case Tok_START:
    case Tok_TRUE:
    case Tok_Tilde:
    case Tok_duration:
    case Tok_ident:
    case Tok_integer:
    case Tok_phrase:
    case Tok_real:
    case Tok_string:
        return true;
    default: return false;
    }
}

static inline bool FIRST_TypeDeclaration(int tt) {
    return tt == Tok_ident;
}

static inline bool FIRST_type(int tt) {
    switch(tt){
    case Tok_ARRAY:
    case Tok_PROCEDURE:
    case Tok_PROCESS:
    case Tok_RECORD:
    case Tok_SIGNAL:
    case Tok_ident:
        return true;
    default: return false;
    }
}

static inline bool FIRST_NamedType(int tt) {
    return tt == Tok_ident;
}

static inline bool FIRST_ArrayType(int tt) {
    return tt == Tok_ARRAY;
}

static inline bool FIRST_RecordType(int tt) {
    return tt == Tok_RECORD;
}

static inline bool FIRST_FieldList(int tt) {
    return tt == Tok_ident;
}

static inline bool FIRST_IdentList(int tt) {
    return tt == Tok_ident;
}

static inline bool FIRST_ProcedureType(int tt) {
    return tt == Tok_PROCEDURE;
}

static inline bool FIRST_ProcessType(int tt) {
    return tt == Tok_PROCESS;
}

static inline bool FIRST_SignalType(int tt) {
    return tt == Tok_SIGNAL;
}

static inline bool FIRST_VariableDeclaration(int tt) {
    return tt == Tok_ident;
}

static inline bool FIRST_designator(int tt) {
    return tt == Tok_ident;
}

static inline bool FIRST_selector(int tt) {
    return tt == Tok_Dot || tt == Tok_Lbrack || tt == Tok_Lpar;
}

static inline bool FIRST_ExpList(int tt) {
    switch(tt){
    case Tok_FALSE:
    case Tok_Lbrack:
    case Tok_Lpar:
    case Tok_Minus:
    case Tok_NIL:
    case Tok_Plus:
    case Tok_START:
    case Tok_TRUE:
    case Tok_Tilde:
    case Tok_duration:
    case Tok_ident:
    case Tok_integer:
    case Tok_phrase:
    case Tok_real:
    case Tok_string:
        return true;
    default: return false;
    }
}

static inline bool FIRST_expression(int tt) {
    switch(tt){
    case Tok_FALSE:
    case Tok_Lbrack:
    case Tok_Lpar:
    case Tok_Minus:
    case Tok_NIL:
    case Tok_Plus:
    case Tok_START:
    case Tok_TRUE:
    case Tok_Tilde:
    case Tok_duration:
    case Tok_ident:
    case Tok_integer:
    case Tok_phrase:
    case Tok_real:
    case Tok_string:
        return true;
    default: return false;
    }
}

static inline bool FIRST_relation(int tt) {
    switch(tt){
    case Tok_Eq:
    case Tok_Geq:
    case Tok_Gt:
    case Tok_Hash:
    case Tok_Leq:
    case Tok_Lt:
        return true;
    default: return false;
    }
}

static inline bool FIRST_SimpleExpression(int tt) {
    switch(tt){
    case Tok_FALSE:
    case Tok_Lbrack:
    case Tok_Lpar:
    case Tok_Minus:
    case Tok_NIL:
    case Tok_Plus:
    case Tok_START:
    case Tok_TRUE:
    case Tok_Tilde:
    case Tok_duration:
    case Tok_ident:
    case Tok_integer:
    case Tok_phrase:
    case Tok_real:
    case Tok_string:
        return true;
    default: return false;
    }
}

static inline bool FIRST_AddOperator(int tt) {
    return tt == Tok_Minus || tt == Tok_OR || tt == Tok_Plus;
}

static inline bool FIRST_term(int tt) {
    switch(tt){
    case Tok_FALSE:
    case Tok_Lbrack:
    case Tok_Lpar:
    case Tok_NIL:
    case Tok_START:
    case Tok_TRUE:
    case Tok_Tilde:
    case Tok_duration:
    case Tok_ident:
    case Tok_integer:
    case Tok_phrase:
    case Tok_real:
    case Tok_string:
        return true;
    default: return false;
    }
}

static inline bool FIRST_MulOperator(int tt) {
    return tt == Tok_Amp || tt == Tok_DIV || tt == Tok_MOD || tt == Tok_Slash || tt == Tok_Star;
}

static inline bool FIRST_factor(int tt) {
    switch(tt){
    case Tok_FALSE:
    case Tok_Lbrack:
    case Tok_Lpar:
    case Tok_NIL:
    case Tok_START:
    case Tok_TRUE:
    case Tok_Tilde:
    case Tok_duration:
    case Tok_ident:
    case Tok_integer:
    case Tok_phrase:
    case Tok_real:
    case Tok_string:
        return true;
    default: return false;
    }
}

static inline bool FIRST_literal(int tt) {
    switch(tt){
    case Tok_FALSE:
    case Tok_NIL:
    case Tok_TRUE:
    case Tok_duration:
    case Tok_integer:
    case Tok_phrase:
    case Tok_real:
    case Tok_string:
        return true;
    default: return false;
    }
}

static inline bool FIRST_ArrayConstructor(int tt) {
    return tt == Tok_Lbrack;
}

static inline bool FIRST_StartExpression(int tt) {
    return tt == Tok_START;
}

static inline bool FIRST_statement(int tt) {
    switch(tt){
    case Tok_EXIT:
    case Tok_FOR:
    case Tok_IF:
    case Tok_LOOP:
    case Tok_PAR:
    case Tok_START:
    case Tok_WHILE:
    case Tok_WITH:
    case Tok_ident:
        return true;
    default: return false;
    }
}

static inline bool FIRST_assignOrCall(int tt) {
    return tt == Tok_ident;
}

static inline bool FIRST_StatementSequence(int tt) {
    switch(tt){
    case Tok_EXIT:
    case Tok_FOR:
    case Tok_IF:
    case Tok_LOOP:
    case Tok_PAR:
    case Tok_START:
    case Tok_WHILE:
    case Tok_WITH:
    case Tok_ident:
        return true;
    default: return false;
    }
}

static inline bool FIRST_IfStatement(int tt) {
    return tt == Tok_IF;
}

static inline bool FIRST_WhileStatement(int tt) {
    return tt == Tok_WHILE;
}

static inline bool FIRST_ForStatement(int tt) {
    return tt == Tok_FOR;
}

static inline bool FIRST_LoopStatement(int tt) {
    return tt == Tok_LOOP;
}

static inline bool FIRST_ParStatement(int tt) {
    return tt == Tok_PAR;
}

static inline bool FIRST_WithStatement(int tt) {
    return tt == Tok_WITH;
}

static inline bool FIRST_binding(int tt) {
    return tt == Tok_ident;
}

static inline bool FIRST_FormalParameters(int tt) {
    return tt == Tok_Lpar;
}

static inline bool FIRST_FPSection(int tt) {
    return tt == Tok_VAR || tt == Tok_ident;
}

static inline bool FIRST_ProcedureDeclaration(int tt) {
    return tt == Tok_PROCEDURE;
}

static inline bool FIRST_ProcessDeclaration(int tt) {
    return tt == Tok_PROCESS;
}

static inline bool FIRST_DeclarationSequence(int tt) {
    return tt == Tok_CONST || tt == Tok_PROCEDURE || tt == Tok_PROCESS || tt == Tok_TYPE || tt == Tok_VAR;
}

static inline bool FIRST_module(int tt) {
    return tt == Tok_MODULE;
}

static inline bool FIRST_ImportList(int tt) {
    return tt == Tok_IMPORT;
}

static inline bool FIRST_import(int tt) {
    return tt == Tok_ident;
}

namespace
{
    class PhraseScanner : public Scanner2
    {
    public:
        PhraseLexer lex;
        PhraseScanner(const QByteArray& text, const QString& path, quint32 row, quint32 col):
            lex(text, path, row, col) {}
        Token next() { return lex.nextToken(); }
        Token peek(int offset) { return lex.peekToken(offset); }
        QString source() const { return QString(); } //  TODO
    };
}

Parser2::~Parser2()
{
    if( thisMod )
        Declaration::deleteAll(thisMod);
}

void Parser2::RunParser() {
    errors.clear();
    next();
    Kanon();
}

Declaration* Parser2::takeResult()
{
    Declaration* res = thisMod;
    thisMod = 0;
    return res;
}

void Parser2::next() {
    cur = la;
    la = scanner->next();
    while( la.d_type == Tok_Invalid ) {
        errors << Error(la.d_val, la.toRowCol(), la.d_sourcePath);
        la = scanner->next();
    }
}

Token Parser2::peek(int off) {
    if( off == 1 )
        return la;
    else if( off == 0 )
        return cur;
    else
        return scanner->peek(off-1);
}

void Parser2::invalid(const char* what) {
    errors << Error(QString("invalid %1").arg(what), la.toRowCol(), la.d_sourcePath);
}

bool Parser2::expect(int tt, bool pkw, const char* where) {
    Q_UNUSED(pkw);
    if( la.d_type == tt) { next(); return true; }
    else { errors << Error(QString("'%1' expected in %2").arg(tokenTypeString(tt)).arg(where),
                           la.toRowCol(), la.d_sourcePath); return false; }
}

void Parser2::Kanon() {
    module();
}

Expression* Parser2::number() {
    Expression* res = Expression::createFromToken(la.d_type,la.toRowCol());
    if( la.d_type == Tok_integer ) {
        expect(Tok_integer, false, "number");
        bool ok;
        const qint64 v = cur.d_val.toLongLong(&ok);
        if( !ok || v > (Q_INT64_C(1) << 53) )
            error(cur, "integer literal exceeds 53 bits");
        res->val = v;
        res->type = mdl->getType(BasicType::INTEGER);
    } else if( la.d_type == Tok_real ) {
        expect(Tok_real, false, "number");
        res->val = cur.d_val.toDouble();
        res->type = mdl->getType(BasicType::REAL);
    } else
        invalid("number");
    return res;
}

Qualident Parser2::qualident() {
    Qualident res;
    if( ( peek(1).d_type == Tok_ident && peek(2).d_type == Tok_Dot )  ) {
        expect(Tok_ident, false, "qualident");
        res.first = cur.d_val;
        expect(Tok_Dot, false, "qualident");
    }
    expect(Tok_ident, false, "qualident");
    res.second = cur.d_val;
    return res;
}

Parser2::IdentDef Parser2::identdef() {
    IdentDef res;
    res.visi = IdentDef::Private;
    expect(Tok_ident, false, "identdef");
    res.name = cur;
    if( la.d_type == Tok_Star ) {
        expect(Tok_Star, false, "identdef");
        res.visi = IdentDef::Public;
    }
    return res;
}

void Parser2::ConstDeclaration() {
    const IdentDef id = identdef();
    expect(Tok_Eq, false, "ConstDeclaration");
    Expression* e = ConstExpression();
    Declaration* d = addDecl(id, Declaration::ConstDecl);
    if( d == 0 )
    {
        delete e;
        return;
    }
    d->expr = e;
}

Expression* Parser2::ConstExpression() {
    return expression();
}

void Parser2::TypeDeclaration() {
    const IdentDef id = identdef();
    expect(Tok_Eq, false, "TypeDeclaration");

    // declare the type immediately so it is known in the forthcoming declaration
    Declaration* d = addDecl(id,Declaration::TypeDecl);
    Type* t = 0;
    if( FIRST_NamedType(la.d_type) ) {
        t = NamedType();
    }else
    {
        t = type(false);
        if( t && d && t->decl == 0 )
        {
            t->decl = d;
            d->ownstype = true;
        }else if( t && d == 0 )
            addHelper(t);
    }
    if( d )
        d->type = t;
}

Type* Parser2::type(bool deanonymize) {
    Type* res = 0;
    if( FIRST_NamedType(la.d_type) ) {
        res = NamedType();
    } else if( FIRST_ArrayType(la.d_type) ) {
        res = ArrayType();
    } else if( FIRST_RecordType(la.d_type) ) {
        res = RecordType();
    } else if( FIRST_ProcedureType(la.d_type) ) {
        res = ProcedureType();
    } else if( FIRST_ProcessType(la.d_type) ) {
        res = ProcessType();
    } else if( FIRST_SignalType(la.d_type) ) {
        res = SignalType();
    } else
        invalid("type");
    if( res && res->form != Type::NameRef && deanonymize )
        addHelper(res);
    return res;
}

Type* Parser2::NamedType() {
    const Token t = la;
    Qualident q = qualident();
    Type* res = new Type();
    res->form = Type::NameRef;
    Declaration* helper = addHelper(res);
    helper->pos = t.toRowCol();
    helper->data = QVariant::fromValue(q);
    return res;
}

Type* Parser2::ArrayType() {
    expect(Tok_ARRAY, true, "ArrayType");
    Type* arr = new Type();
    arr->form = Type::Array;
    if( FIRST_ConstExpression(la.d_type) ) {
        arr->expr = ConstExpression();
    }
    expect(Tok_OF, true, "ArrayType");
    arr->base = type();
    return arr;
}

Type* Parser2::RecordType() {
    expect(Tok_RECORD, true, "RecordType");
    Type* rec = new Type();
    rec->form = Type::Record;
    mdl->openScope(0);
    if( FIRST_FieldList(la.d_type) ) {
        FieldList();
        while( la.d_type == Tok_Semi || FIRST_FieldList(la.d_type) ) {
            if( la.d_type == Tok_Semi )
                expect(Tok_Semi, false, "RecordType");
            FieldList();
        }
    }
    rec->subs = AstModel::toList(mdl->closeScope(true));
    Declaration* outer = mdl->getTopScope();
    for( int i = 0; i < rec->subs.size(); i++ )
        rec->subs[i]->outer = outer;
    expect(Tok_END, true, "RecordType");
    return rec;
}

void Parser2::FieldList() {
    const IdentDefList l = IdentList();
    expect(Tok_Colon, false, "FieldList");
    Type* t = type();
    for(int i = 0; i < l.size(); i++ )
    {
        Declaration* d = addDecl(l[i],Declaration::Field);
        if( d == 0 )
            continue;
        d->type = t;
    }
}

Parser2::IdentDefList Parser2::IdentList() {
    IdentDefList res;
    res << identdef();
    while( la.d_type == Tok_Comma || FIRST_identdef(la.d_type) ) {
        if( la.d_type == Tok_Comma )
            expect(Tok_Comma, false, "IdentList");
        res << identdef();
    }
    return res;
}

Type* Parser2::ProcedureType() {
    expect(Tok_PROCEDURE, true, "ProcedureType");
    mdl->openScope(0);
    Type* p = new Type();
    p->form = Type::Proc;
    Type* ret = mdl->getType(BasicType::NoType);
    if( FIRST_FormalParameters(la.d_type) ) {
        ret = FormalParameters();
    }
    p->subs = AstModel::toList(mdl->closeScope(true));
    p->base = ret;
    return p;
}

Type* Parser2::ProcessType() {
    expect(Tok_PROCESS, true, "ProcessType");
    mdl->openScope(0);
    Type* p = new Type();
    p->form = Type::Process;
    const Token t = la;
    Type* ret = mdl->getType(BasicType::NoType);
    if( FIRST_FormalParameters(la.d_type) ) {
        ret = FormalParameters();
    }
    if( ret != mdl->getType(BasicType::NoType) )
        error(t, "a process type has no result type");
    p->subs = AstModel::toList(mdl->closeScope(true));
    p->base = mdl->getType(BasicType::NoType);
    return p;
}

Type* Parser2::SignalType() {
    expect(Tok_SIGNAL, true, "SignalType");
    Type* s = new Type();
    s->form = Type::Signal;
    if( la.d_type == Tok_OF ) {
        expect(Tok_OF, true, "SignalType");
        s->base = type();
    }
    return s;
}

void Parser2::VariableDeclaration() {
    const IdentDefList ids = IdentList();
    expect(Tok_Colon, false, "VariableDeclaration");
    Type* t = type();
    Declaration* outer = mdl->getTopScope();
    foreach( const IdentDef& id, ids )
    {
        Declaration* d = addDecl(id,outer->kind == Declaration::Module ?
                                     Declaration::VarDecl : Declaration::LocalDecl);
        if( d == 0 )
            continue;
        d->outer = outer;
        d->type = t;
    }
}

Expression* Parser2::designator(bool needsLvalue) {
    // designator results in an lvalue if possible, unless needsLvalue is false
    const Token t = la;
    Qualident q = qualident();
    Expression* res = new Expression(Expression::NameRef, t.toRowCol());
    // we don't know here whether quali is real, or whether it is a select of a local
    res->val = QVariant::fromValue(q);

    while( FIRST_selector(la.d_type) ) {
        // inlined selector
        if( la.d_type == Tok_Dot ) {
            expect(Tok_Dot, false, "selector");
            expect(Tok_ident, false, "selector");
            Expression* tmp = new Expression(Expression::Select, cur.toRowCol() );
            tmp->val = QVariant::fromValue(cur.d_val);
            tmp->lhs = res;
            res = tmp;
        } else if( la.d_type == Tok_Lbrack ) {
            expect(Tok_Lbrack, false, "selector");
            // a[i, j] is a[i][j]
            Expression* tmp = new Expression(Expression::Index, cur.toRowCol() );
            tmp->lhs = res;
            res = tmp;
            res->rhs = expression();
            while( la.d_type == Tok_Comma ) {
                expect(Tok_Comma, false, "ExpList");
                tmp = new Expression(Expression::Index, cur.toRowCol() );
                tmp->lhs = res;
                res = tmp;
                res->rhs = expression();
            }
            expect(Tok_Rbrack, false, "selector");
        } else if( la.d_type == Tok_Lpar ) {
            expect(Tok_Lpar, false, "selector");
            Expression* tmp = new Expression(Expression::Call, cur.toRowCol() );
            tmp->lhs = res; // proc
            res = tmp;
            if( FIRST_ExpList(la.d_type) ) {
                res->rhs = ExpList();
            }
            expect(Tok_Rpar, false, "selector");
        } else
            invalid("selector");
    }

    res->needsLval = needsLvalue;
    return res;
}

Expression* Parser2::ExpList() {
    Expression* first = expression();
    Expression* last = first;
    while( last && last->next )
        last = last->next;
    while( la.d_type == Tok_Comma ) {
        expect(Tok_Comma, false, "ExpList");
        Expression* e = expression();
        if( first == 0 ) {
            first = e;
        } else if( e ) {
            last->next = e;
        }
        if( e ) {
            last = e;
            while( last->next )
                last = last->next;
        }
    }
    return first;
}

Expression* Parser2::expression(bool lvalue) {
    Expression* res = SimpleExpression(lvalue);
    if( FIRST_relation(la.d_type) ) {
        const Token tok = la;
        Expression* tmp = Expression::createFromToken(relation(), tok.toRowCol());
        tmp->lhs = res;
        tmp->type = mdl->getType(BasicType::BOOLEAN);
        res = tmp;
        res->rhs = SimpleExpression(false);
    }
    return res;
}

quint8 Parser2::relation() {
    if( la.d_type == Tok_Eq ) {
        expect(Tok_Eq, false, "relation");
    } else if( la.d_type == Tok_Hash ) {
        expect(Tok_Hash, false, "relation");
    } else if( la.d_type == Tok_Lt ) {
        expect(Tok_Lt, false, "relation");
    } else if( la.d_type == Tok_Leq ) {
        expect(Tok_Leq, false, "relation");
    } else if( la.d_type == Tok_Gt ) {
        expect(Tok_Gt, false, "relation");
    } else if( la.d_type == Tok_Geq ) {
        expect(Tok_Geq, false, "relation");
    } else
        invalid("relation");
    return cur.d_type;
}

Expression* Parser2::SimpleExpression(bool lvalue) {
    quint8 op = 0;
    const Token tok = la;
    if( la.d_type == Tok_Plus ) {
        expect(Tok_Plus, false, "SimpleExpression");
        op = Tok_Plus;
    } else if( la.d_type == Tok_Minus ) {
        expect(Tok_Minus, false, "SimpleExpression");
        op = Tok_Minus;
    }
    Expression* res = term(lvalue);
    if( op != 0 ) {
        Expression* tmp = new Expression(op == Tok_Plus ? Expression::Plus : Expression::Minus, tok.toRowCol());
        tmp->lhs = res;
        tmp->type = res ? res->type : 0;
        res = tmp;
    }
    while( FIRST_AddOperator(la.d_type) ) {
        const Token tok = la;
        Expression* tmp = Expression::createFromToken(AddOperator(), tok.toRowCol());
        tmp->lhs = res;
        res = tmp;
        res->rhs = term(false);
    }
    return res;
}

quint8 Parser2::AddOperator() {
    if( la.d_type == Tok_Plus ) {
        expect(Tok_Plus, false, "AddOperator");
    } else if( la.d_type == Tok_Minus ) {
        expect(Tok_Minus, false, "AddOperator");
    } else if( la.d_type == Tok_OR ) {
        expect(Tok_OR, true, "AddOperator");
    } else
        invalid("AddOperator");
    return cur.d_type;
}

Expression* Parser2::term(bool lvalue) {
    Expression* res = factor(lvalue);
    while( FIRST_MulOperator(la.d_type) ) {
        const Token tok = la;
        Expression* tmp = Expression::createFromToken(MulOperator(),tok.toRowCol());
        tmp->lhs = res;
        res = tmp;
        res->rhs = factor();
    }
    return res;
}

quint8 Parser2::MulOperator() {
    if( la.d_type == Tok_Star ) {
        expect(Tok_Star, false, "MulOperator");
    } else if( la.d_type == Tok_Slash ) {
        expect(Tok_Slash, false, "MulOperator");
    } else if( la.d_type == Tok_DIV ) {
        expect(Tok_DIV, true, "MulOperator");
    } else if( la.d_type == Tok_MOD ) {
        expect(Tok_MOD, true, "MulOperator");
    } else if( la.d_type == Tok_Amp ) {
        expect(Tok_Amp, false, "MulOperator");
    } else
        invalid("MulOperator");
    return cur.d_type;
}

Expression* Parser2::factor(bool lvalue) {
    Expression* res = 0;
    if( FIRST_literal(la.d_type) ) {
        res = literal();
    } else if( FIRST_ArrayConstructor(la.d_type) ) {
        res = ArrayConstructor();
    } else if( FIRST_designator(la.d_type) ) {
        res = designator(lvalue);
    } else if( la.d_type == Tok_Lpar ) {
        expect(Tok_Lpar, false, "factor");
        res = expression();
        expect(Tok_Rpar, false, "factor");
    } else if( la.d_type == Tok_Tilde ) {
        expect(Tok_Tilde, false, "factor");
        res = new Expression(Expression::Not, cur.toRowCol());
        res->lhs = factor();
    } else if( FIRST_StartExpression(la.d_type) ) {
        res = StartExpression();
    } else
        invalid("factor");
    return res;
}

Expression* Parser2::literal() {
    Expression* res = 0;
    if( FIRST_number(la.d_type) ) {
        res = number();
    } else if( la.d_type == Tok_string ) {
        expect(Tok_string, false, "literal");
        res = new Expression(Expression::Literal, cur.toRowCol());
        res->type = mdl->getType(BasicType::STRING);
        res->val = cur.d_val;
    } else if( la.d_type == Tok_duration ) {
        res = duration();
    } else if( la.d_type == Tok_phrase ) {
        res = phrase();
    } else if( la.d_type == Tok_TRUE ) {
        expect(Tok_TRUE, true, "literal");
        res = new Expression(Expression::Literal, cur.toRowCol());
        res->type = mdl->getType(BasicType::BOOLEAN);
        res->val = true;
    } else if( la.d_type == Tok_FALSE ) {
        expect(Tok_FALSE, true, "literal");
        res = new Expression(Expression::Literal, cur.toRowCol());
        res->type = mdl->getType(BasicType::BOOLEAN);
        res->val = false;
    } else if( la.d_type == Tok_NIL ) {
        expect(Tok_NIL, true, "literal");
        res = new Expression(Expression::Literal, cur.toRowCol());
        res->type = mdl->getType(BasicType::Nil);
    } else
        invalid("literal");
    return res;
}

Expression* Parser2::duration() {
    // duration ::= digit {digit} ('n' | 'N') {'.'}; the value is in ticks
    expect(Tok_duration, false, "literal");
    Expression* res = new Expression(Expression::Literal, cur.toRowCol());
    res->type = mdl->getType(BasicType::INTEGER);
    res->duration = true;
    const QByteArray& str = cur.d_val;
    int n = str.indexOf('n');
    if( n < 0 )
        n = str.indexOf('N');
    const qint64 ticks = Ticks::fromNoteValue(1, str.left(n).toUInt(), str.size() - n - 1);
    if( ticks < 0 )
        error(cur, QString("note value '%1' is not an integral number of ticks").arg(str.constData()));
    res->val = qMax(ticks, qint64(0));
    return res;
}

Expression* Parser2::phrase() {
    expect(Tok_phrase, false, "literal");
    Expression* res = new Expression(Expression::PhraseLit, cur.toRowCol());
    res->type = mdl->getType(BasicType::PHRASE);
    PhraseScanner s(cur.d_val.mid(1, cur.d_val.size() - 2), cur.d_sourcePath, cur.d_lineNr, cur.d_colNr + 1);
    PhraseParser2 p(&s);
    p.RunParser();
    foreach( const PhraseParser2::Error& e, p.errors )
        errors << Error(e.msg, e.pos, e.path);
    res->val = QVariant::fromValue(p.takeResult());
    return res;
}

Expression* Parser2::ArrayConstructor() {
    expect(Tok_Lbrack, false, "ArrayConstructor");
    Expression* res = new Expression(Expression::Constructor, cur.toRowCol());
    if( FIRST_ExpList(la.d_type) ) {
        res->rhs = ExpList();
    }
    expect(Tok_Rbrack, false, "ArrayConstructor");
    return res;
}

Expression* Parser2::StartExpression() {
    expect(Tok_START, true, "StartExpression");
    Expression* res = new Expression(Expression::Start, cur.toRowCol());
    res->type = mdl->getType(BasicType::TASK);
    res->lhs = designator(false);
    return res;
}

Statement* Parser2::statement() {
    Statement* res = 0;
    if( FIRST_assignOrCall(la.d_type) ) {
        res = assignOrCall();
    } else if( FIRST_IfStatement(la.d_type) ) {
        res = IfStatement();
    } else if( FIRST_WhileStatement(la.d_type) ) {
        res = WhileStatement();
    } else if( FIRST_ForStatement(la.d_type) ) {
        res = ForStatement();
    } else if( FIRST_LoopStatement(la.d_type) ) {
        res = LoopStatement();
    } else if( la.d_type == Tok_EXIT ) {
        expect(Tok_EXIT, true, "statement");
        res = new Statement(Statement::Exit, cur.toRowCol());
    } else if( FIRST_ParStatement(la.d_type) ) {
        res = ParStatement();
    } else if( FIRST_WithStatement(la.d_type) ) {
        res = WithStatement();
    } else if( FIRST_StartExpression(la.d_type) ) {
        expect(Tok_START, true, "statement");
        res = new Statement(Statement::Start, cur.toRowCol());
        res->lhs = designator(false);
    }
    return res;
}

Statement* Parser2::assignOrCall() {
    const Token t = la;
    Expression* lhs = designator(true);
    if( la.d_type == Tok_ColonEq ) {
        expect(Tok_ColonEq, false, "assignOrCall");
        Statement* stat = new Statement(Statement::Assig, cur.toRowCol());
        stat->lhs = lhs;
        stat->rhs = expression();
        return stat;
    }else
    {
        Statement* stat = new Statement(Statement::Call, t.toRowCol());
        if( lhs )
            lhs->needsLval = false;
        stat->lhs = lhs;
        return stat;
    }
}

Statement* Parser2::StatementSequence(bool withEnd) {
    Statement* first = 0;
    Statement* last = 0;
    while( FIRST_statement(la.d_type) ) {
        Statement* stat = statement();
        if( stat == 0 )
            break;
        if( first )
            first->append(stat, last);
        else {
            first = stat;
            last = stat->getLast();
        }
        if( la.d_type == Tok_Semi )
            expect(Tok_Semi, false, "StatementSequence");
    }
    if( first && withEnd )
    {
        Statement* end = new Statement(Statement::End, la.toRowCol());
        first->append(end, last);
    }
    return first;
}

Statement* Parser2::IfStatement() {
    expect(Tok_IF, true, "IfStatement");
    Statement* first = new Statement(Statement::If,cur.toRowCol());
    Statement* last = first;
    first->rhs = expression();
    expect(Tok_THEN, true, "IfStatement");
    first->body = StatementSequence();
    while( la.d_type == Tok_ELSIF ) {
        expect(Tok_ELSIF, true, "IfStatement");
        Statement* stat = new Statement(Statement::Elsif,cur.toRowCol());
        stat->rhs = expression();
        expect(Tok_THEN, true, "IfStatement");
        stat->body = StatementSequence();
        first->append(stat, last);
    }
    if( la.d_type == Tok_ELSE ) {
        expect(Tok_ELSE, true, "IfStatement");
        Statement* stat = new Statement(Statement::Else,cur.toRowCol());
        stat->body = StatementSequence();
        first->append(stat, last);
    }
    expect(Tok_END, true, "IfStatement");
    return first;
}

Statement* Parser2::WhileStatement() {
    expect(Tok_WHILE, true, "WhileStatement");
    Statement* res = new Statement(Statement::While, cur.toRowCol());
    res->rhs = expression();
    expect(Tok_DO, true, "WhileStatement");
    res->body = StatementSequence();
    expect(Tok_END, true, "WhileStatement");
    return res;
}

Statement* Parser2::ForStatement() {
    expect(Tok_FOR, true, "ForStatement");
    Statement* res = new Statement(Statement::ForAssig, cur.toRowCol());
    expect(Tok_ident, false, "ForStatement");
    res->lhs = new Expression(Expression::NameRef, cur.toRowCol() );
    res->lhs->val = QVariant::fromValue(Qualident(QByteArray(),cur.d_val));
    res->lhs->needsLval = true;
    expect(Tok_ColonEq, false, "ForStatement");
    res->rhs = expression();
    expect(Tok_TO, true, "ForStatement");
    Statement* forby = new Statement(Statement::ForToBy, cur.toRowCol());
    res->append(forby);
    forby->lhs = expression(); // to
    if( la.d_type == Tok_BY ) {
        expect(Tok_BY, true, "ForStatement");
        forby->rhs = ConstExpression(); // by
    }
    expect(Tok_DO, true, "ForStatement");
    res->body = StatementSequence();
    expect(Tok_END, true, "ForStatement");
    return res;
}

Statement* Parser2::LoopStatement() {
    expect(Tok_LOOP, true, "LoopStatement");
    Statement* res = new Statement(Statement::Loop, cur.toRowCol());
    res->body = StatementSequence();
    expect(Tok_END, true, "LoopStatement");
    return res;
}

Statement* Parser2::ParStatement() {
    expect(Tok_PAR, true, "ParStatement");
    Statement* res = new Statement(Statement::Par, cur.toRowCol());
    Statement* branch = 0;
    Statement* last = 0;
    const RowCol pos = la.toRowCol();
    Statement* first = StatementSequence();
    if( first )
    {
        branch = new Statement(Statement::Branch, pos);
        branch->body = first;
        last = branch;
    }
    res->body = branch;
    while( la.d_type == Tok_Bar ) {
        expect(Tok_Bar, false, "ParStatement");
        branch = new Statement(Statement::Branch, la.toRowCol());
        branch->body = StatementSequence();
        if( res->body )
            res->body->append(branch, last);
        else {
            res->body = branch;
            last = branch;
        }
    }
    if( la.d_type == Tok_UNTIL ) {
        expect(Tok_UNTIL, true, "ParStatement");
        res->rhs = expression();
    }
    expect(Tok_END, true, "ParStatement");
    return res;
}

Statement* Parser2::WithStatement() {
    expect(Tok_WITH, true, "WithStatement");
    Statement* res = new Statement(Statement::With, cur.toRowCol());
    Expression* lhsLast = 0;
    Expression* rhsLast = 0;
    while( true ) {
        // inlined binding
        expect(Tok_ident, false, "binding");
        Expression* name = new Expression(Expression::NameRef, cur.toRowCol() );
        name->val = QVariant::fromValue(Qualident(QByteArray(),cur.d_val));
        expect(Tok_Eq, false, "binding");
        Expression* value = expression();
        if( value == 0 )
            value = new Expression(Expression::Invalid, cur.toRowCol());
        if( res->lhs == 0 )
        {
            res->lhs = name;
            res->rhs = value;
            lhsLast = name;
            rhsLast = value;
            while( lhsLast->next )
                lhsLast = lhsLast->next;
            while( rhsLast->next )
                rhsLast = rhsLast->next;
        }else
        {
            lhsLast->next = name;
            lhsLast = name;
            rhsLast->next = value;
            rhsLast = value;
            while( rhsLast->next )
                rhsLast = rhsLast->next;
        }
        if( la.d_type == Tok_Comma || FIRST_binding(la.d_type) ) {
            if( la.d_type == Tok_Comma )
                expect(Tok_Comma, false, "WithStatement");
        }else
            break;
    }
    expect(Tok_DO, true, "WithStatement");
    res->body = StatementSequence();
    expect(Tok_END, true, "WithStatement");
    return res;
}

Type* Parser2::FormalParameters() {
    // the parameters are added to the current scope; returns the result type
    expect(Tok_Lpar, false, "FormalParameters");
    if( FIRST_FPSection(la.d_type) ) {
        FPSection();
        while( la.d_type == Tok_Semi || FIRST_FPSection(la.d_type) ) {
            if( la.d_type == Tok_Semi )
                expect(Tok_Semi, false, "FormalParameters");
            FPSection();
        }
    }
    expect(Tok_Rpar, false, "FormalParameters");
    Type* res = 0;
    if( la.d_type == Tok_Colon ) {
        expect(Tok_Colon, false, "FormalParameters");
        res = type();
    }
    if(res == 0)
        res = mdl->getType(BasicType::NoType);
    return res;
}

void Parser2::FPSection() {
    bool varParam = false;
    if( la.d_type == Tok_VAR ) {
        expect(Tok_VAR, true, "FPSection");
        varParam = true;
    }
    expect(Tok_ident, false, "FPSection");
    TokenList l;
    l << cur;
    while( la.d_type == Tok_Comma || la.d_type == Tok_ident ) {
        if( la.d_type == Tok_Comma )
            expect(Tok_Comma, false, "FPSection");
        expect(Tok_ident, false, "FPSection");
        l << cur;
    }
    expect(Tok_Colon, false, "FPSection");
    Type* t = type();
    for(int i = 0; i < l.size(); i++ )
    {
        Declaration* d = addDecl(l[i], Declaration::Private, Declaration::ParamDecl);
        if( d == 0 )
            continue;
        d->varParam = varParam;
        d->type = t;
    }
}

void Parser2::ProcedureDeclaration(bool isProcess) {
    if( isProcess )
        expect(Tok_PROCESS, true, "ProcessDeclaration");
    else
        expect(Tok_PROCEDURE, true, "ProcedureDeclaration");
    const char* where = isProcess ? "ProcessDeclaration" : "ProcedureDeclaration";

    const IdentDef id = identdef();
    Declaration* procDecl = addDecl(id, isProcess ? Declaration::Process : Declaration::Procedure);
    Declaration* dummy = 0;
    if( procDecl == 0 )
    {
        // continue parsing with a declaration which is not in the scope
        procDecl = dummy = new Declaration();
        procDecl->kind = isProcess ? Declaration::Process : Declaration::Procedure;
        procDecl->name = id.name.d_val;
    }
    procDecl->outer = mdl->getTopScope();
    mdl->openScope(procDecl);

    procDecl->type = mdl->getType(BasicType::NoType);
    if( FIRST_FormalParameters(la.d_type) ) {
        const Token t = la;
        procDecl->type = FormalParameters();
        if( isProcess && procDecl->type != mdl->getType(BasicType::NoType) )
            error(t, "a process has no result type");
    }
    if( la.d_type == Tok_Semi )
        expect(Tok_Semi, false, where);
    DeclarationSequence();
    Statement* body = 0;
    if( la.d_type == Tok_BEGIN ) {
        expect(Tok_BEGIN, true, where);
        body = StatementSequence(false);
    }
    if( la.d_type == Tok_RETURN ) {
        expect(Tok_RETURN, true, where);
        if( isProcess )
            error(cur, "a process cannot return a value");
        Statement* ret = new Statement(Statement::Return, cur.toRowCol());
        ret->rhs = expression();
        if( body )
            body->append(ret);
        else
            body = ret;
    }
    Statement* end = new Statement(Statement::End, la.toRowCol());
    if( body )
        body->append(end);
    else
        body = end;
    procDecl->body = body;
    expect(Tok_END, true, where);
    expect(Tok_ident, false, where);
    if( cur.d_type == Tok_ident && procDecl->name.constData() != cur.d_val.constData() )
        error(cur, QString("name after END differs from %1 name").arg(isProcess ? "process" : "procedure"));

    mdl->closeScope();
    if( dummy )
        Declaration::deleteAll(dummy);
}

void Parser2::DeclarationSequence() {
    if( la.d_type == Tok_CONST ) {
        expect(Tok_CONST, true, "DeclarationSequence");
        while( FIRST_ConstDeclaration(la.d_type) ) {
            ConstDeclaration();
            if( la.d_type == Tok_Semi )
                expect(Tok_Semi, false, "DeclarationSequence");
        }
    }
    if( la.d_type == Tok_TYPE ) {
        expect(Tok_TYPE, true, "DeclarationSequence");
        while( FIRST_TypeDeclaration(la.d_type) ) {
            TypeDeclaration();
            if( la.d_type == Tok_Semi )
                expect(Tok_Semi, false, "DeclarationSequence");
        }
    }
    if( la.d_type == Tok_VAR ) {
        expect(Tok_VAR, true, "DeclarationSequence");
        while( FIRST_VariableDeclaration(la.d_type) ) {
            VariableDeclaration();
            if( la.d_type == Tok_Semi )
                expect(Tok_Semi, false, "DeclarationSequence");
        }
    }
    while( FIRST_ProcedureDeclaration(la.d_type) || FIRST_ProcessDeclaration(la.d_type) ) {
        ProcedureDeclaration(FIRST_ProcessDeclaration(la.d_type));
        if( la.d_type == Tok_Semi )
            expect(Tok_Semi, false, "DeclarationSequence");
    }
}

void Parser2::module() {
    if( la.d_type != Tok_MODULE )
    {
        la.d_sourcePath = scanner->source();
        la.d_lineNr = 1;
        error(la,"not a Kanon module");
        return;
    }
    Declaration* m = new Declaration();
    m->kind = Declaration::Module;
    if( thisMod )
        Declaration::deleteAll(thisMod);
    thisMod = m;
    mdl->openScope(m);

    expect(Tok_MODULE, true, "module");
    expect(Tok_ident, false, "module");
    m->name = cur.d_val;
    m->pos = cur.toRowCol();

    ModuleData md;
    md.source = scanner->source();
    md.fullName = cur.d_val;

    if( la.d_type == Tok_Semi )
        expect(Tok_Semi, false, "module");
    if( FIRST_ImportList(la.d_type) ) {
        ImportList();
    }
    DeclarationSequence();
    // the module body is the root process
    if( la.d_type == Tok_BEGIN ) {
        expect(Tok_BEGIN, true, "module");
        m->body = StatementSequence();
    }else
        m->body = new Statement(Statement::End, la.toRowCol());
    expect(Tok_END, true, "module");
    expect(Tok_ident, false, "module");
    if( cur.d_type == Tok_ident && m->name.constData() != cur.d_val.constData() )
        error(cur, "name after END differs from module name");
    md.end = cur.toRowCol();
    if( la.d_type == Tok_Dot )
        expect(Tok_Dot, false, "module");
    m->data = QVariant::fromValue(md);
    mdl->closeScope();
}

void Parser2::ImportList() {
    expect(Tok_IMPORT, false, "ImportList");
    import();
    while( la.d_type == Tok_Comma || FIRST_import(la.d_type) ) {
        if( la.d_type == Tok_Comma ) {
            expect(Tok_Comma, false, "ImportList");
        }
        import();
    }
    if( la.d_type == Tok_Semi ) {
        expect(Tok_Semi, false, "ImportList");
    }
}

void Parser2::import() {
    // import ::= ident [ ':=' ident ], i.e. localName := moduleName
    expect(Tok_ident, false, "import");
    const Token localName = cur;
    Token name = cur;
    if( la.d_type == Tok_ColonEq ) {
        expect(Tok_ColonEq, false, "import");
        expect(Tok_ident, false, "import");
        name = cur;
    }
    Declaration* importDecl = addDecl(localName, Declaration::Private, Declaration::Import);
    if( importDecl == 0 )
        return;
    Import imp;
    imp.name = name.d_val;
    imp.importedAt = name.toRowCol();
    imp.importer = thisMod;
    importDecl->data = QVariant::fromValue(imp);
}

Declaration* Parser2::addDecl(const Token& id, quint8 visi, quint8 mode)
{
    if( id.d_type != Tok_ident )
        return 0;
    Declaration* d = mdl->addDecl(id.d_val);
    if( d == 0 )
    {
        error( id, "a declaration with this name already exists");
        return 0;
    }
    d->kind = mode;
    d->visi = visi;
    d->pos = id.toRowCol();
    return d;
}

Declaration* Parser2::addDecl(const Parser2::IdentDef& id, quint8 mode)
{
    return addDecl(id.name, id.visi, mode);
}

void Parser2::error(const Token& t, const QString& msg)
{
    Q_ASSERT(!msg.isEmpty());
    errors << Error(msg, t.toRowCol(), t.d_sourcePath);
}

void Parser2::error(const RowCol& pos, const QString& msg)
{
    Q_ASSERT(!msg.isEmpty());
    errors << Error(msg, pos, scanner->source());
}

Declaration* Parser2::addHelper(Type* t)
{
    Declaration* decl = mdl->addHelper();
    // anonymous types are owned by helper declarations which live as long as the module
    decl->type = t;
    decl->ownstype = true;
    decl->outer = thisMod;
    t->decl = decl;
    t->anonymous = true;
    return decl;
}

static inline bool FIRST_element(int tt) {
    switch(tt){
    case KanPhrase::Tok_note:
    case KanPhrase::Tok_rest:
    case KanPhrase::Tok_octave:
    case KanPhrase::Tok_Gt:
    case KanPhrase::Tok_Lt:
    case KanPhrase::Tok_dynamic:
    case KanPhrase::Tok_Lbrack:
    case KanPhrase::Tok_Bar:
        return true;
    default: return false;
    }
}

PhraseParser2::~PhraseParser2()
{
    if( result )
        delete result;
}

void PhraseParser2::RunParser() {
    errors.clear();
    next();
    KanonPhrase();
}

PhraseElem* PhraseParser2::takeResult()
{
    PhraseElem* res = result;
    result = 0;
    return res;
}

void PhraseParser2::next() {
    cur = la;
    la = scanner->next();
    while( la.d_type == KanPhrase::Tok_Invalid ) {
        errors << Error(la.d_val, la.toRowCol(), la.d_sourcePath);
        la = scanner->next();
    }
}

void PhraseParser2::invalid(const char* what) {
    errors << Error(QString("invalid %1").arg(what), la.toRowCol(), la.d_sourcePath);
}

bool PhraseParser2::expect(int tt, const char* where) {
    if( la.d_type == tt) { next(); return true; }
    else
    {
        errors << Error(QString("'%1' expected in %2").arg(tokenTypeString(tt)).arg(where),
                           la.toRowCol(), la.d_sourcePath); return false;
    }
}

void PhraseParser2::error(const Token& t, const QString& msg)
{
    errors << Error(msg, t.toRowCol(), t.d_sourcePath);
}

void PhraseParser2::KanonPhrase() {
    if( result )
        delete result;
    result = phrase(KanPhrase::Tok_Eof);
    if( la.d_type != KanPhrase::Tok_Eof )
        invalid("phrase");
}

PhraseElem* PhraseParser2::phrase(int closing) {
    PhraseElem* first = 0;
    PhraseElem* last = 0;
    while( FIRST_element(la.d_type) ) {
        PhraseElem* e = element();
        if( e == 0 )
            continue; // bar line
        if( first == 0 )
            first = e;
        else
            last->next = e;
        last = e;
        while( last->next )
            last = last->next;
    }
    if( la.d_type != closing && la.d_type != KanPhrase::Tok_Eof )
    {
        invalid("element");
        next();
    }
    return first;
}

PhraseElem* PhraseParser2::element() {
    if( la.d_type == KanPhrase::Tok_note ) {
        return chord();
    } else if( la.d_type == KanPhrase::Tok_rest ) {
        expect(KanPhrase::Tok_rest, "element");
        PhraseElem* res = new PhraseElem(PhraseElem::Rest, cur.toRowCol());
        int pos = 1;
        res->lens << length(cur.d_val, pos);
        if( la.d_type == KanPhrase::Tok_Star )
            res->count = repeat();
        return res;
    } else if( la.d_type == KanPhrase::Tok_octave ) {
        expect(KanPhrase::Tok_octave, "element");
        PhraseElem* res = new PhraseElem(PhraseElem::Octave, cur.toRowCol());
        res->val = cur.d_val[1] - '0';
        return res;
    } else if( la.d_type == KanPhrase::Tok_Gt ) {
        expect(KanPhrase::Tok_Gt, "element");
        return new PhraseElem(PhraseElem::Up, cur.toRowCol());
    } else if( la.d_type == KanPhrase::Tok_Lt ) {
        expect(KanPhrase::Tok_Lt, "element");
        return new PhraseElem(PhraseElem::Down, cur.toRowCol());
    } else if( la.d_type == KanPhrase::Tok_dynamic ) {
        expect(KanPhrase::Tok_dynamic, "element");
        PhraseElem* res = new PhraseElem(PhraseElem::Dynamic, cur.toRowCol());
        const QByteArray mark = cur.d_val.mid(1);
        if( ::isdigit(mark[0]) )
        {
            const int v = mark.toInt();
            if( v > 127 )
                error(cur, "velocity must be 0 to 127");
            res->val = qMin(v, 127);
        }else
        {
            static const char* names[] = { "ppp", "pp", "p", "mp", "mf", "f", "ff", "fff", 0 };
            static const quint8 vals[] = { 16, 33, 49, 64, 80, 96, 112, 127 };
            for( int i = 0; names[i]; i++ )
            {
                if( mark == names[i] )
                    res->val = vals[i];
            }
        }
        return res;
    } else if( la.d_type == KanPhrase::Tok_Lbrack ) {
        return group();
    } else if( la.d_type == KanPhrase::Tok_Bar ) {
        expect(KanPhrase::Tok_Bar, "element");
        return 0;
    } else
        invalid("element");
    return 0;
}

PhraseElem* PhraseParser2::chord() {
    PhraseElem* first = note();
    if( la.d_type == KanPhrase::Tok_Slash )
    {
        PhraseElem* res = new PhraseElem(PhraseElem::Chord, first->pos);
        res->sub = first;
        PhraseElem* last = first;
        while( last->next )
            last = last->next;
        while( la.d_type == KanPhrase::Tok_Slash ) {
            expect(KanPhrase::Tok_Slash, "chord");
            last->next = note();
            last = last->next;
            while( last->next )
                last = last->next;
        }
        first = res;
    }
    if( la.d_type == KanPhrase::Tok_Star )
        first->count = repeat();
    return first;
}

PhraseElem* PhraseParser2::note() {
    // note ::= ('a'..'g') ['#' | 'b'] [length] {'~' [length]}
    expect(KanPhrase::Tok_note, "chord");
    PhraseElem* res = new PhraseElem(PhraseElem::Note, cur.toRowCol());
    if( cur.d_type != KanPhrase::Tok_note )
        return res;
    static const qint8 steps[] = { 9, 11, 0, 2, 4, 5, 7 }; // a b c d e f g
    const QByteArray& str = cur.d_val;
    res->pitch = steps[ str[0] - 'a' ];
    int pos = 1;
    if( pos < str.size() && str[pos] == '#' )
    {
        res->pitch++;
        pos++;
    }else if( pos < str.size() && str[pos] == 'b' )
    {
        res->pitch--;
        pos++;
    }
    res->lens << length(str, pos);
    while( pos < str.size() && str[pos] == '~' )
    {
        pos++;
        res->lens << length(str, pos);
    }
    return res;
}

quint32 PhraseParser2::length(const QByteArray& str, int& pos)
{
    // length ::= digit {digit} {'.'}; returns 0 if there is no length
    const int start = pos;
    while( pos < str.size() && ::isdigit(str[pos]) )
        pos++;
    if( pos == start )
        return 0;
    const quint32 den = str.mid(start, pos - start).toUInt();
    int dots = 0;
    while( pos < str.size() && str[pos] == '.' )
    {
        dots++;
        pos++;
    }
    const qint64 ticks = Ticks::fromNoteValue(1, den, dots);
    if( ticks <= 0 )
    {
        error(cur, QString("note value '%1' is not an integral number of ticks").
              arg(str.mid(start, pos - start).constData()));
        return 0;
    }
    return ticks;
}

PhraseElem* PhraseParser2::group() {
    expect(KanPhrase::Tok_Lbrack, "group");
    PhraseElem* res = new PhraseElem(PhraseElem::Group, cur.toRowCol());
    res->sub = phrase(KanPhrase::Tok_Rbrack);
    expect(KanPhrase::Tok_Rbrack, "group");
    if( la.d_type == KanPhrase::Tok_Star )
        res->count = repeat();
    return res;
}

quint16 PhraseParser2::repeat() {
    expect(KanPhrase::Tok_Star, "repeat");
    expect(KanPhrase::Tok_integer, "repeat");
    const int n = cur.d_val.toInt();
    if( cur.d_type != KanPhrase::Tok_integer )
        return 1;
    if( n < 1 || n > 0xffff )
    {
        error(cur, "repeat count must be 1 to 65535");
        return 1;
    }
    return n;
}
