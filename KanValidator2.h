#ifndef KAN_VALIDATOR2_H
#define KAN_VALIDATOR2_H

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

#include "KanAst.h"

namespace Kan
{
    class Importer {
    public:
        virtual Declaration* loadModule( const Import& imp ) = 0;
    };

    class Validator2
    {
    public:
        Validator2(AstModel* mdl, Importer* imp = 0, bool xref = false);
        ~Validator2();

        bool validate(Declaration* module);
        Xref takeXref();

        struct Error {
            QString msg;
            RowCol pos;
            QString path;
            Error( const QString& m, const RowCol& pos, const QString& p):msg(m),pos(pos),path(p){}
        };
        QList<Error> errors;
    protected:
        void Module(Declaration* module);
        Declaration* ImportList(Declaration* import);
        void ImportDecl(Declaration* import);
        Declaration* DeclSeq(Declaration* d);
        void decl(Declaration* d);
        void ConstDecl(Declaration* d);
        void TypeDecl(Declaration* d);
        void VarDecl(Declaration* d);
        void ProcDecl(Declaration* proc);
        void ProcBody(Declaration* proc);
        void Type_(Type* t);
        void ArrayType(Type* t);
        void RecordType(Type* t);
        void ProcType(Type* t);
        void SignalType(Type* t);
        void NamedType(Type* t);

        void Body(Statement* s);
        void StatSeq(Statement* s);
        Statement* Statement_(Statement* s);
        void assig(Statement* s);
        void call(Statement* s);
        void start(Statement* s);
        Statement* IfStat(Statement* s);
        void WhileStat(Statement* s);
        Statement* ForStat(Statement* s);
        void LoopStat(Statement* s);
        void ExitStat(Statement* s);
        void ReturnStat(Statement* s);
        void ParStat(Statement* s);
        void WithStat(Statement* s);

        bool ConstExpr(Expression* e);
        bool Expr(Expression* e);
        bool relation(Expression* e);
        bool unaryOp(Expression* e);
        bool arithOp(Expression* e);
        bool logicOp(Expression* e);
        bool nameRef(Expression* e);
        bool select(Expression* e);
        bool index(Expression* e);
        bool call(Expression* e);
        bool start(Expression* e);
        bool constructor(Expression* e);
        bool builtin(Expression* call, quint8 id);
        bool args(Expression* call, const DeclList& formals, const QString& what);

        bool assigCompat(Type* lhs, Expression* rhs) const;
        bool paramCompat(Declaration* formal, Expression* actual) const;
        bool sameType(Type* lhs, Type* rhs) const;
        bool matchFormals(const DeclList& a, const DeclList& b) const;
        bool procCompat(Type* procType, Declaration* proc) const;
        Type* deref(Type* t) const;
        Type* typeOf(Expression* e) const { return e ? deref(e->type) : 0; }
        bool isInt(Expression* e) const;
        bool isNum(Expression* e) const;
        bool is(Expression* e, int form) const;
        void requireProcess(const RowCol& pos, const char* what);
        void error(const RowCol& pos, const QString& msg);
        void markDecl(Declaration*, int kind = Symbol::Decl);
        Symbol* markRef(Declaration*, const RowCol&);

        typedef QPair<Declaration*,Declaration*> ResolvedQ;
        ResolvedQ find(const Qualident& q, const RowCol& pos);
        Declaration* find(const QByteArray& name) const;
    private:
        AstModel* mdl;
        Importer* imp;
        Declaration* module;
        QString sourcePath;
        QList<Declaration*> scopeStack;
        QList<int> loopDepth;
        bool inProcess;
        bool hasReturn;
        Symbol* first;
        Symbol* last;
        QHash<Declaration*,SymList> xref;
    };
}

#endif // KAN_VALIDATOR2_H
