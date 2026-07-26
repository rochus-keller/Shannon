#ifndef KAN_AST_H
#define KAN_AST_H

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

// adopted from Luon

#include <QByteArray>
#include <QVariant>
#include <QHash>
#include "KanRowCol.h"

namespace Kan
{
    class Declaration;
    class Expression;
    class Statement;

    struct BasicType
    {
        enum Type {
               Undefined,
               NoType,
               Nil,
               BOOLEAN,
               INTEGER, // also pitches, velocities, channels and durations in ticks
               REAL,
               STRING,
               PHRASE,
               TASK,
               Max
             };
        static const char* name[];
    };

    struct Builtin
    {
        enum Type {
            // functions
            ABS, COS, EXP, FLOOR, FLT, HIRE, LEN, LENGTH, LN, MAX, MIDIIN, MIN, MKPHRASE,
            NOTES, NOW, ODD, PITCHES, RAND, RATE, READMIDI, ROUND, SECONDS, SIN, SQRT,
            // procedures
            ASSERT, BEND, CC, DEC, EMIT, INC, KILL, NEW, NOTE, PRINT, PATCH, PEDAL, SOFT, TEMPO,
            // processes
            AWAIT, PLAY, WAIT,
            Max
        };
        static const char* name[];
        static bool isProcess(int b) { return b >= AWAIT && b < Max; }
    };

    struct EnvVar
    {
        enum Type { PART, GATE, LOUD, STRETCH, TRANSPOSE, VNOISE, TNOISE, LNOISE, RESTRIKE, Max };
        static const char* name[];
    };

    struct Ticks
    {
        enum { PerQuarter = 480, PerWhole = 4 * PerQuarter };
        // value of num/den with dots in ticks; -1 if not an integral number of ticks
        static qint64 fromNoteValue(quint32 num, quint32 den, int dots);
    };

    class Type
    {
    public:
        enum Form { Record = BasicType::Max, Array, Proc, Process, Signal, NameRef };
        uint form : 8;
        uint anonymous : 1;
        uint validated : 1;
        Type* base; // element type, return type, signal value type, resolved NameRef
        QList<Declaration*> subs; // record fields, params of proc/process type, owned
        Declaration* decl; // includes pos and name for NameRefs
        Expression* expr; // array length, owned

        bool isNumber() const { return form == BasicType::INTEGER || form == BasicType::REAL; }
        bool isReference() const { return form == Record || form == Array || form == BasicType::TASK; }
        bool isStructured() const { return form == Record || form == Array; }
        Declaration* find(const QByteArray& name) const;

        Type():form(0),anonymous(false),validated(false),base(0),decl(0),expr(0){}
        ~Type();
    };

    class Declaration
    {
    public:
        enum Kind { Invalid, Helper, Scope, Module, TypeDecl, Builtin, EnvDecl, ConstDecl, Import, Field,
                    VarDecl, LocalDecl, Procedure, Process, ParamDecl,
                    Max };
        enum { IdWidth = 16, NoSlot = (1 << IdWidth) - 1 };
        Declaration* link; // member list or imported module decl
        Declaration* outer; // the owning declaration
        Statement* body; // procs, processes and module, owned
        Type* type; // procs: return type, otherwise type of decl
        QByteArray name;
        RowCol pos;
        enum Visi { NA, Private, Public };
        uint visi : 2;
        uint varParam : 1;
        uint ownstype : 1;
        uint inList : 1; // private
        uint validated : 1;
        uint hasErrors : 1;
        uint kind : 4;
        uint id : IdWidth; // built-in code, env var code, local/param number
        QVariant data; // value for Const, Import for Import, ModuleData for Module, Qualident for NameRef helper
        Expression* expr; // const decl

        Declaration(quint8 kind = 0):link(0),outer(0),body(0),type(0),visi(0),varParam(0),ownstype(0),inList(0),
            validated(0),hasErrors(0),kind(kind),id(NoSlot),expr(0),next(0){}

        QList<Declaration*> getParams() const;
        bool isLvalue() const { return kind == VarDecl || kind == LocalDecl || kind == ParamDecl; }
        bool isPublic() const { return visi == Public; }
        Declaration* getNext() const { return next; }
        Declaration* find(const QByteArray& name, bool recursive = true);
        Declaration* getModule();
        void appendMember(Declaration*);
        RowCol getEndPos() const;
        QByteArray scopedName(bool withModule = false) const;
        static void deleteAll(Declaration*);

        ~Declaration();
    private:
        Declaration* next; // list of all declarations in outer scope
        friend class AstModel;
        friend class Validator2;
    };
    typedef QList<Declaration*> DeclList;

    class Symbol
    {
    public:
        enum Kind { Invalid, Module, Decl, DeclRef };
        quint8 kind;
        quint8 len;
        RowCol pos;
        Declaration* decl;
        Symbol* next; // circular list of all symbols of a module
        Symbol():kind(Invalid),len(0),decl(0),next(0){}
        static void deleteAll(Symbol*);
    };

    typedef QList<Symbol*> SymList;

    struct Xref {
        Symbol* syms;
        QHash<Declaration*,SymList> uses;
        Xref():syms(0){}
    };

    class PhraseElem
    {
    public:
        enum Kind { Invalid, Note, Rest, Chord, Octave, Up, Down, Dynamic, Group };
        quint8 kind;
        qint8 pitch; // Note: semitones from C of the current octave incl. accidental, -1..12
        quint8 val; // Octave: 0..9; Dynamic: velocity 0..127
        quint16 count; // repeat count of Note, Rest, Chord, Group
        RowCol pos;
        QList<quint32> lens; // Note, Rest: value in ticks, 0 means sticky; Note: further entries are ties
        PhraseElem* sub;  // Chord: the notes, the first defines the length; Group: the elements; owned
        PhraseElem* next; // owned

        PhraseElem(Kind k = Invalid, const RowCol& rc = RowCol()):kind(k),pitch(0),val(0),count(1),
            pos(rc),sub(0),next(0){}
        ~PhraseElem();

        static void append(PhraseElem* list, PhraseElem* elem);
        static QList<PhraseElem*> getList(PhraseElem*);
    };

    class Expression {
    public:
        enum Kind {
            Invalid,
            Plus, Minus, Not, // Unary
            Eq, Neq, Lt, Leq, Gt, Geq, // Relation
            Add, Sub, Or, // AddOp
            Mul, Fdiv, Div, Mod, And, // MulOp
            DeclRef, // val is declaration
            Select, // f.g, val is field name
            Index, // a[i]
            Call, // lhs is proc, rhs is args
            Start, // START p(args), lhs is the Call
            Literal,
            PhraseLit, // val is PhraseElem*, owned
            Constructor, // [a, b, c], rhs is elements
            NameRef, // temporary, will be resolved by validator to DeclRef and ConstVal
            ConstVal,
            MAX
        };
#ifdef _DEBUG
        Kind kind;
#else
        quint8 kind;
#endif
        uint needsLval : 1;
        uint duration : 1; // Literal written as note value
        RowCol pos;
        Type* type;
        QVariant val;
        Expression* lhs; // for unary and binary ops, owned
        Expression* rhs; // for binary ops, owned
        Expression* next; // for args and constructor elems, owned

        bool isConst() const;
        bool isLvalue() const;
        void appendRhs(Expression*);
        static int getCount(const Expression* list);
        static void append(Expression* list, Expression* elem);
        static QList<Expression*> getList(Expression* exp);
        static Expression* createFromToken(quint16,const RowCol&);

        Expression(Kind k = Invalid, const RowCol& rc = RowCol()):
            kind(k),needsLval(false),duration(false),pos(rc),type(0),lhs(0),rhs(0),next(0){}
        ~Expression();
    };

    typedef QList<Expression*> ExpList;

    struct Import {
        QByteArray name;  // the name of the imported module
        Declaration* importer;
        RowCol importedAt;
        Declaration* resolved; // module
        Import():importer(0),resolved(0){}
    };

    class Statement {
    public:
        enum Kind { Invalid,
            Assig, Call, Start, If, Elsif, Else, While, ForAssig, ForToBy, Loop, Exit, Return,
            Par, // body is a list of Branch, rhs is UNTIL expression
            Branch, // body is the statement sequence of a PAR branch
            With, // lhs are the env var NameRefs, rhs the values in the same order, body
            End
        };
        quint8 kind;

        RowCol pos;
        Expression* lhs; // owns: proc, assig lhs, for variable, to, with names
        Expression* rhs; // owns: rhs, args, cond, return, by, until, with values
        Statement* body; // owns: then, loop, branch bodies

        Statement(Kind k = Invalid, const RowCol& pos = RowCol()):kind(k),pos(pos),lhs(0),rhs(0),
            body(0),next(0),inList(false) {}
        Statement* getLast() const;
        Statement* getNext() const { return next; }
        void append(Statement*s);
        void append(Statement*s, Statement*& last);
        static void deleteAll(Statement*);
    private:
        ~Statement();

        Statement* next; // owns: list of statements
        bool inList;
    };

    struct ModuleData {
        QString source;
        QByteArray fullName;
        RowCol end;
    };

    typedef QPair<QByteArray,QByteArray> Qualident;

    class AstModel
    {
    public:
        AstModel();
        ~AstModel();

        void openScope(Declaration* scope);
        Declaration* closeScope(bool takeMembers = false);
        Declaration* addDecl(const QByteArray&);
        Declaration* addHelper();
        Declaration* findDecl(const QByteArray&, bool recursive = true) const;
        Declaration* findDecl(Declaration* import, const QByteArray&) const;
        Declaration* getTopScope() const;
        Declaration* getTopModule() const;

        Type* getType(quint8 basicType) const { return types[basicType]; }
        Type* getIntArray() const { return intArray; }
        Type* getTone() const { return tone; }
        Type* getToneArray() const { return toneArray; }
        Type* getVoice() const { return voice; }
        Type* getPhraseArray() const { return phraseArray; }
        Type* getIntSignal() const { return intSignal; }

        static void cleanupGlobals();
        static DeclList toList(Declaration* d);
    friend class Validator2;
    protected:
        Type* newType(int form);
        Type* addType(const QByteArray& name, int form);
        void addBuiltin(const QByteArray& name, Builtin::Type);
        void addEnvVar(const QByteArray& name, EnvVar::Type, Type*);
    private:
        QList<Declaration*> scopes;
        Declaration* helper;
        quint32 helperId;
        static Declaration* globalScope;
        static Type* types[BasicType::Max];
        static Type* intArray;
        static Type* tone; // predeclared RECORD t, p, d, v: INTEGER END
        static Type* toneArray;
        static Type* voice; // predeclared RECORD name, instrument, font: STRING; port, chan, patch, bank: INTEGER END
        static Type* phraseArray;
        static Type* intSignal;
    };
}

Q_DECLARE_METATYPE(Kan::Import)
Q_DECLARE_METATYPE(Kan::Declaration*)
Q_DECLARE_METATYPE(Kan::Expression*)
Q_DECLARE_METATYPE(Kan::PhraseElem*)
Q_DECLARE_METATYPE(Kan::ModuleData)
Q_DECLARE_METATYPE(Kan::Symbol*)

#endif // KAN_AST_H
