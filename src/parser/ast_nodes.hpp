#ifndef TULPAR_AST_NODES_HPP
#define TULPAR_AST_NODES_HPP

#include <memory>
#include <string>
#include <vector>
#include <variant>
#include <optional>
#include <type_traits>
#include <utility>
#include "../lexer/lexer.hpp"

// Forward declarations
struct ASTNode;

// Source location for error messages
struct SourceLocation {
    int line;
    int column;
    
    SourceLocation(int l = 0, int c = 0) : line(l), column(c) {}
};

// Data type enumeration
enum DataType {
    TYPE_UNKNOWN = 0,
    TYPE_INT,
    TYPE_FLOAT,
    TYPE_STRING,
    TYPE_BOOL,
    TYPE_CUSTOM,
    TYPE_ARRAY,
    TYPE_ARRAY_INT,
    TYPE_ARRAY_FLOAT,
    TYPE_ARRAY_STR,
    TYPE_ARRAY_BOOL,
    TYPE_ARRAY_JSON,
    TYPE_JSON,
    TYPE_VOID,
    // Donus tipi YAZILMAMIS fonksiyon. TYPE_VOID'den AYRI tutulur cunku
    // "deger uretmiyor" ile "kullanici yazmadi" ayni sey degil: `func f(n)
    // { return n+1; }` deger donduruyor. Ikisi ayni sentinel'i paylastigi
    // surece "VOID atamasi hatadir" degismezi kurulamiyordu — denendi,
    // 221 dosyanin 77'sinde yanlis pozitif verdi (2026-09-09).
    // Codegen ve LSP acisindan TYPE_VOID ile AYNI davranir; fark yalniz
    // typeinfer'in denetim kararlarinda.
    TYPE_UNSPECIFIED
};

// ============================================================================
// Literal Nodes
// ============================================================================

struct IntLiteral {
    long long value;
    SourceLocation loc;
    // K027: `Renk.MAVI` katlamasindan geldiyse enum'un adi (typeinfer nominal
    // denetimi ve `match` tamligi icin); duz sayi literalinde bos. Kodgen
    // gormez (enum hala int).
    std::string enum_name;

    IntLiteral(long long v, SourceLocation l) : value(v), loc(l) {}
};

struct FloatLiteral {
    double value;
    SourceLocation loc;
    
    FloatLiteral(double v, SourceLocation l) : value(v), loc(l) {}
};

struct StringLiteral {
    std::string value;
    SourceLocation loc;
    
    StringLiteral(const std::string& v, SourceLocation l) : value(v), loc(l) {}
};

struct BoolLiteral {
    bool value;
    SourceLocation loc;
    
    BoolLiteral(bool v, SourceLocation l) : value(v), loc(l) {}
};

struct NullLiteral {
    SourceLocation loc;

    explicit NullLiteral(SourceLocation l) : loc(l) {}
};

struct Identifier {
    std::string name;
    SourceLocation loc;
    
    Identifier(const std::string& n, SourceLocation l) : name(n), loc(l) {}
};

// ============================================================================
// Expression Nodes
// ============================================================================

struct BinaryOp {
    std::unique_ptr<ASTNode> left;
    std::unique_ptr<ASTNode> right;
    TulparTokenType op;
    SourceLocation loc;
    
    BinaryOp(std::unique_ptr<ASTNode> l, std::unique_ptr<ASTNode> r,
             TulparTokenType o, SourceLocation location)
        : left(std::move(l)), right(std::move(r)), op(o), loc(location) {}
};

struct TernaryOp {
    std::unique_ptr<ASTNode> condition;
    std::unique_ptr<ASTNode> then_branch;
    std::unique_ptr<ASTNode> else_branch;
    SourceLocation loc;

    TernaryOp(std::unique_ptr<ASTNode> c, std::unique_ptr<ASTNode> t,
              std::unique_ptr<ASTNode> e, SourceLocation location)
        : condition(std::move(c)), then_branch(std::move(t)),
          else_branch(std::move(e)), loc(location) {}
};

struct UnaryOp {
    std::unique_ptr<ASTNode> operand;
    TulparTokenType op;
    SourceLocation loc;
    
    UnaryOp(std::unique_ptr<ASTNode> operand, TulparTokenType o, SourceLocation l)
        : operand(std::move(operand)), op(o), loc(l) {}
};

struct ArrayLiteral {
    std::vector<std::unique_ptr<ASTNode>> elements;
    SourceLocation loc;
    
    ArrayLiteral(std::vector<std::unique_ptr<ASTNode>> elems, SourceLocation l)
        : elements(std::move(elems)), loc(l) {}
};

struct ObjectLiteral {
    std::vector<std::pair<std::string, std::unique_ptr<ASTNode>>> fields;
    // Non-empty only for a `TypeName{...}` destructuring pattern in a match
    // arm: the named struct type the pattern matches against. Plain object
    // literals (`{ x: 0 }`) leave this empty.
    std::string type_name;
    SourceLocation loc;

    ObjectLiteral(std::vector<std::pair<std::string, std::unique_ptr<ASTNode>>> f,
                  SourceLocation l)
        : fields(std::move(f)), loc(l) {}
};

struct ArrayAccess {
    std::unique_ptr<ASTNode> object;
    std::unique_ptr<ASTNode> index;
    SourceLocation loc;
    
    ArrayAccess(std::unique_ptr<ASTNode> obj, std::unique_ptr<ASTNode> idx,
                SourceLocation l)
        : object(std::move(obj)), index(std::move(idx)), loc(l) {}
};

struct FunctionCall {
    std::string name;
    std::vector<std::unique_ptr<ASTNode>> arguments;
    std::optional<std::vector<std::string>> argument_names;
    std::unique_ptr<ASTNode> receiver; // For method calls
    std::unique_ptr<ASTNode> callee;   // For calling arbitrary expressions (indirect calls)
    // Acik jenerik tip argumanlari: `ilk<int>(xs)` (2026-11-26). Kodgen gormez
    // (tip silme); typeinfer T'yi bunlarla on-baglar.
    std::vector<DataType> type_args;
    SourceLocation loc;
    
    FunctionCall(const std::string& n,
                 std::vector<std::unique_ptr<ASTNode>> args,
                 SourceLocation l)
        : name(n), arguments(std::move(args)), receiver(nullptr), callee(nullptr), loc(l) {}

    FunctionCall(std::unique_ptr<ASTNode> c,
                 std::vector<std::unique_ptr<ASTNode>> args,
                 SourceLocation l)
        : name(""), arguments(std::move(args)), receiver(nullptr), callee(std::move(c)), loc(l) {}
};

// ============================================================================
// Statement Nodes
// ============================================================================

struct Parameter {
    std::string name;
    DataType type;
    std::optional<std::string> custom_type;
    // `Dusman[] d` — dizi tipinin ELEMAN struct adi (P1.1). Yalniz dizi
    // tipleri icin dolu; codegen tipli struct dizisi yerelini bundan tanir.
    std::optional<std::string> elem_custom_type;
    DataType row_type = TYPE_UNKNOWN;  // `int[][] d`: satir tipi (int[]) — yalniz ipucu
    // K027: `func f(Renk r)` (tip int kalir); `Renk[] rs` icin ELEMAN enum'u
    // (tip int[] kalir). Hangisi oldugunu `type` soyler.
    std::optional<std::string> enum_type;
    // JENERIK (2026-11-26): `func f<T>(T x, T[] xs)` — "T" ya da "T[]".
    // Kodgen gormez (tip silinir: parametre tipsiz/`array`); typeinfer cagri
    // yerinde T'yi baglar.
    std::string generic;
    // `func f(int x, int y = 5)` (2026-12-27): SABIT varsayilan ya da null.
    // shared_ptr: Parameter kopyalanabilir kalsin.
    std::shared_ptr<ASTNode> default_value;

    Parameter(const std::string& n, DataType t)
        : name(n), type(t) {}
};

struct VariableDecl {
    std::string name;
    DataType data_type;
    std::optional<std::string> custom_type;
    std::optional<std::string> elem_custom_type;  // `Dusman[] d` (P1.1)
    DataType row_type = TYPE_UNKNOWN;             // `int[][] d`: int[] (bkz. Parameter)
    std::optional<std::string> enum_type;         // K027: `Renk r` / `Renk[] rs` (bkz. Parameter)
    // `Kutu<int> k` (jenerik struct ornegi): tip argumanlari, typeinfer icin.
    std::vector<DataType> generic_args;
    std::unique_ptr<ASTNode> initializer;
    bool is_moved;
    // `const int x = 5;` — yeniden atama YASAK. Denetim ayristiricida
    // (bkz. parser.cpp reject_const_write) yapiliyor, yani bu bayrak
    // bugun codegen'i etkilemiyor; AST'de durmasinin sebebi LSP/fmt gibi
    // sonraki tuketicilerin bilgiyi KAYBETMEMESI.
    bool is_const;
    // `@thread_local int x = 0;` (K040): her thread'in kendi kopyasi. Yalniz
    // ust duzey global'de anlamli; baslatici ana thread'de kosar, diger
    // thread'ler sifirdan baslar.
    bool is_thread_local = false;
    SourceLocation loc;
    
    VariableDecl(const std::string& n, DataType dt,
                 std::unique_ptr<ASTNode> init, SourceLocation l)
        : name(n), data_type(dt), initializer(std::move(init)),
          is_moved(false), is_const(false), loc(l) {}
};

struct Assignment {
    std::string name;                       // simple lvalue: variable name
    std::unique_ptr<ASTNode> target;        // complex lvalue: arr[i], arr[i][j], obj.f
    std::unique_ptr<ASTNode> value;
    SourceLocation loc;

    // Simple form: name = value;
    Assignment(const std::string& n, std::unique_ptr<ASTNode> v, SourceLocation l)
        : name(n), target(nullptr), value(std::move(v)), loc(l) {}

    // Complex form: <target-expr> = value;
    Assignment(std::unique_ptr<ASTNode> tgt,
               std::unique_ptr<ASTNode> v, SourceLocation l)
        : name(""), target(std::move(tgt)), value(std::move(v)), loc(l) {}
};

struct CompoundAssign {
    std::string name;                       // basit hedef: degisken adi
    // Karmasik hedef: `a[i] += 5`, `j["n"] *= 2`. Assignment / IncrementOp
    // ile AYNI kalip. Eskiden yoktu: `a[i] += 5` ACIK ayristirma hatasiydi
    // (sessiz degildi ama `a[i]++` calisirken tutarsizdi).
    std::unique_ptr<ASTNode> target;
    TulparTokenType op;
    std::unique_ptr<ASTNode> value;
    SourceLocation loc;

    CompoundAssign(const std::string& n, TulparTokenType o,
                   std::unique_ptr<ASTNode> v, SourceLocation l)
        : name(n), target(nullptr), op(o), value(std::move(v)), loc(l) {}

    CompoundAssign(std::unique_ptr<ASTNode> tgt, TulparTokenType o,
                   std::unique_ptr<ASTNode> v, SourceLocation l)
        : name(""), target(std::move(tgt)), op(o), value(std::move(v)), loc(l) {}
};

struct IncrementOp {
    std::string name;                 // basit hedef: degisken adi
    // Karmasik hedef: `a[0]++`, `j["n"]++`. Assignment ile AYNI kalip.
    // Eskiden yoktu ve `a[0]++` SESSIZ HIC-ISLEMDI (parser `++` token'ini
    // tuketip atiyordu) — bkz. parse_postfix.
    std::unique_ptr<ASTNode> target;
    SourceLocation loc;

    IncrementOp(const std::string& n, SourceLocation l)
        : name(n), target(nullptr), loc(l) {}
    IncrementOp(std::unique_ptr<ASTNode> tgt, SourceLocation l)
        : name(""), target(std::move(tgt)), loc(l) {}
};

struct DecrementOp {
    std::string name;
    std::unique_ptr<ASTNode> target;
    SourceLocation loc;

    DecrementOp(const std::string& n, SourceLocation l)
        : name(n), target(nullptr), loc(l) {}
    DecrementOp(std::unique_ptr<ASTNode> tgt, SourceLocation l)
        : name(""), target(std::move(tgt)), loc(l) {}
};

struct FunctionDecl {
    std::string name;
    std::vector<Parameter> parameters;
    DataType return_type;
    std::optional<std::string> return_custom_type;
    std::optional<std::string> return_enum_type;   // K027: `func f(): Renk` / `: Renk[]`
    std::vector<std::string> type_params;          // `func f<T, U>` (jenerik)
    std::string return_generic;                    // "T" / "T[]" / ""
    std::unique_ptr<ASTNode> body;
    std::optional<std::string> receiver_type; // For methods
    bool is_async = false;                     // `async func` — coroutine
    // `@frame` (K038): govde bir arena kontrol noktasinda kosar — ayristirici
    // arena_save/drop + try/catch olarak SEKER acar; bayrak LSP/typeinfer icin.
    bool is_frame = false;
    // `@no_alloc` (K041): govde (gecisli) yigin ayirmasi yapmamali —
    // typeinfer statik olarak denetler.
    bool no_alloc = false;
    SourceLocation loc;

    FunctionDecl(const std::string& n, std::vector<Parameter> params,
                 DataType ret_type, std::unique_ptr<ASTNode> b, SourceLocation l)
        : name(n), parameters(std::move(params)), return_type(ret_type),
          body(std::move(b)), loc(l) {}
};

struct LambdaExpr {
    std::vector<Parameter> parameters;
    std::unique_ptr<ASTNode> body;
    SourceLocation loc;

    LambdaExpr(std::vector<Parameter> params, std::unique_ptr<ASTNode> b, SourceLocation l)
        : parameters(std::move(params)), body(std::move(b)), loc(l) {}
};

// Rust-style `match subject { pattern => body, _ => body }`. v1 patterns
// are literal expressions (int/str/bool) plus the `_` wildcard. Usable in
// both expression position (each arm body is an expression that yields the
// match's value) and statement position (arm bodies may be blocks).
struct MatchArm {
    std::unique_ptr<ASTNode> pattern;   // nullptr ⇒ `_` wildcard
    std::unique_ptr<ASTNode> body;
};
struct MatchExpr {
    std::unique_ptr<ASTNode> subject;
    std::vector<MatchArm> arms;
    SourceLocation loc;

    MatchExpr(std::unique_ptr<ASTNode> subj, std::vector<MatchArm> a, SourceLocation l)
        : subject(std::move(subj)), arms(std::move(a)), loc(l) {}
};

struct IfStatement {
    std::unique_ptr<ASTNode> condition;
    std::unique_ptr<ASTNode> then_branch;
    std::unique_ptr<ASTNode> else_branch; // nullptr if no else
    SourceLocation loc;
    
    IfStatement(std::unique_ptr<ASTNode> cond, std::unique_ptr<ASTNode> then_b,
                std::unique_ptr<ASTNode> else_b, SourceLocation l)
        : condition(std::move(cond)), then_branch(std::move(then_b)),
          else_branch(std::move(else_b)), loc(l) {}
};

struct WhileLoop {
    std::unique_ptr<ASTNode> condition;
    std::unique_ptr<ASTNode> body;
    SourceLocation loc;
    
    WhileLoop(std::unique_ptr<ASTNode> cond, std::unique_ptr<ASTNode> b,
              SourceLocation l)
        : condition(std::move(cond)), body(std::move(b)), loc(l) {}
};

struct ForLoop {
    std::unique_ptr<ASTNode> init;
    std::unique_ptr<ASTNode> condition;
    std::unique_ptr<ASTNode> increment;
    std::unique_ptr<ASTNode> body;
    SourceLocation loc;
    
    ForLoop(std::unique_ptr<ASTNode> i, std::unique_ptr<ASTNode> c,
            std::unique_ptr<ASTNode> inc, std::unique_ptr<ASTNode> b,
            SourceLocation l)
        : init(std::move(i)), condition(std::move(c)),
          increment(std::move(inc)), body(std::move(b)), loc(l) {}
};

struct ForInLoop {
    std::string variable;
    std::unique_ptr<ASTNode> iterable;
    std::unique_ptr<ASTNode> body;
    SourceLocation loc;
    
    ForInLoop(const std::string& var, std::unique_ptr<ASTNode> iter,
              std::unique_ptr<ASTNode> b, SourceLocation l)
        : variable(var), iterable(std::move(iter)), body(std::move(b)), loc(l) {}
};

struct ReturnStatement {
    std::unique_ptr<ASTNode> value; // nullptr for void return
    SourceLocation loc;
    
    ReturnStatement(std::unique_ptr<ASTNode> v, SourceLocation l)
        : value(std::move(v)), loc(l) {}
};

struct BreakStatement {
    SourceLocation loc;
    BreakStatement(SourceLocation l) : loc(l) {}
};

struct ContinueStatement {
    SourceLocation loc;
    ContinueStatement(SourceLocation l) : loc(l) {}
};

struct Block {
    std::vector<std::unique_ptr<ASTNode>> statements;
    SourceLocation loc;
    
    Block(std::vector<std::unique_ptr<ASTNode>> stmts, SourceLocation l)
        : statements(std::move(stmts)), loc(l) {}
};

struct Program {
    std::vector<std::unique_ptr<ASTNode>> statements;
    
    Program(std::vector<std::unique_ptr<ASTNode>> stmts)
        : statements(std::move(stmts)) {}
};

struct TryCatch {
    std::unique_ptr<ASTNode> try_block;
    std::string catch_var;
    std::unique_ptr<ASTNode> catch_block;
    std::unique_ptr<ASTNode> finally_block; // nullptr if no finally
    SourceLocation loc;
    
    TryCatch(std::unique_ptr<ASTNode> try_b, const std::string& var,
             std::unique_ptr<ASTNode> catch_b, std::unique_ptr<ASTNode> finally_b,
             SourceLocation l)
        : try_block(std::move(try_b)), catch_var(var),
          catch_block(std::move(catch_b)), finally_block(std::move(finally_b)),
          loc(l) {}
};

struct ThrowStatement {
    std::unique_ptr<ASTNode> expression;
    SourceLocation loc;
    
    ThrowStatement(std::unique_ptr<ASTNode> expr, SourceLocation l)
        : expression(std::move(expr)), loc(l) {}
};

struct ImportStatement {
    std::string path;
    // Optional `as <alias>` clause: when non-empty, the imported module's
    // top-level function names are mangled to `<alias>__<name>` and calls
    // within the same module are rewritten in lockstep, so `import "math"
    // as m;` followed by `m__abs(x)` resolves cleanly without colliding
    // with another module that exports `abs`. Empty string preserves the
    // pre-aliasing behaviour (functions land in the global namespace).
    std::string alias;
    SourceLocation loc;

    ImportStatement(const std::string& p, SourceLocation l) : path(p), loc(l) {}
    ImportStatement(const std::string& p, const std::string& a, SourceLocation l)
        : path(p), alias(a), loc(l) {}
};

struct TypeDecl {
    std::string name;
    std::vector<std::string> field_names;
    std::vector<DataType> field_types;
    std::vector<std::optional<std::string>> field_custom_types;
    std::vector<std::unique_ptr<ASTNode>> field_defaults;
    // K037/K035: alanin DEPOLAMA genisligi (bit). 0 = varsayilan (8 baytlik
    // yuva: int/bool i64, float double). 32 = `f32` (field_types FLOAT) /
    // `i32` (field_types INT) — 4 baytlik depolama; degerin dildeki tipi yine
    // float/int (yuklemede genisler, yazmada daralir). Bos ya da kisa vektor =
    // hepsi 0 (sentezlenen tuple struct'lari doldurmaz).
    std::vector<unsigned char> field_bits;
    // `@repr(C)` (K036): yerlesim C'ninki olmak ZORUNDA — butun alanlar
    // skaler, `bool` 1 bayt (field_bits 8). Kodgen struct'i compact sayar.
    bool repr_c = false;
    // `struct Kutu<T> { T deger; }` (jenerik): tip parametreleri ve alan
    // basina hangi parametreye bagli oldugu (-1 = somut tip).
    std::vector<std::string> type_params;
    std::vector<int> field_generic;
    SourceLocation loc;

    TypeDecl(const std::string& n, SourceLocation l) : name(n), loc(l) {}
};

// `enum Ekran { MENU, OYUN = 5, AYAR }` — adlandirilmis tamsayi sabitleri
// (P0.2, 2026-09-21). Uyeler bildirim sirasinda, degerleriyle. Ayristirici
// her `Ekran.MENU` erisimini IntLiteral'e KATLAR ve `Ekran` tip adini
// TYPE_INT'e cozer; yani bu dugum codegen/typeinfer icin bir sey ifade
// etmez (AST_ENUM_DECL, no-op). Dugum yine de AST'de duruyor: LSP
// (tamamlama/hover), `tulpar doc` ve bicimlendirici bilgiyi KAYBETMESIN.
// Kapsam: yalniz ust duzey ve ayni dosya — import edilen modulun enum'u
// ice aktaran dosyada gorunmez (v2: modul cozumlemesi ayristiriciya girer).
struct EnumDecl {
    std::string name;
    std::vector<std::pair<std::string, long long>> members;
    SourceLocation loc;

    EnumDecl(const std::string& n, SourceLocation l) : name(n), loc(l) {}
};

// ============================================================================
// Main AST Node Variant
// ============================================================================

struct ASTNode {
    using Variant = std::variant<
        IntLiteral,
        FloatLiteral,
        StringLiteral,
        BoolLiteral,
        NullLiteral,
        Identifier,
        BinaryOp,
        TernaryOp,
        UnaryOp,
        ArrayLiteral,
        ObjectLiteral,
        ArrayAccess,
        FunctionCall,
        VariableDecl,
        Assignment,
        CompoundAssign,
        IncrementOp,
        DecrementOp,
        FunctionDecl,
        IfStatement,
        WhileLoop,
        ForLoop,
        ForInLoop,
        ReturnStatement,
        BreakStatement,
        ContinueStatement,
        Block,
        Program,
        TryCatch,
        ThrowStatement,
        ImportStatement,
        TypeDecl,
        LambdaExpr,
        MatchExpr,
        EnumDecl>;

    Variant value;

    ASTNode() = default;
    ASTNode(const ASTNode &) = default;
    ASTNode(ASTNode &&) noexcept = default;
    ASTNode &operator=(const ASTNode &) = default;
    ASTNode &operator=(ASTNode &&) noexcept = default;

    template <typename T,
              typename = std::enable_if_t<!std::is_same_v<std::decay_t<T>, ASTNode>>>
    ASTNode(T &&v) : value(std::forward<T>(v)) {}
};

#endif // TULPAR_AST_NODES_HPP
