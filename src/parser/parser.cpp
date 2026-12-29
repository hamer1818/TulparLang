#include "parser.hpp"
#include <cctype>
#include "ast_visitor.hpp"
#include "../common/localization.hpp"
#include "../common/diagnostics.hpp"
#include <algorithm>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <stdexcept>

// ============================================================================
// Parser Constructor and Helper Methods
// ============================================================================

Parser::Parser(std::vector<Token> tokens)
    : tokens_(std::move(tokens)), position_(0) {
    if (tokens_.empty()) {
        throw std::runtime_error("Parser: Empty token list");
    }
    decl_scopes_.emplace_back();  // kuresel kapsam
}

// ---------------------------------------------------------------------------
// `const` kapsam yigini (bkz. parser.hpp'deki gerekce)
// ---------------------------------------------------------------------------

void Parser::scope_push() { decl_scopes_.emplace_back(); }

void Parser::scope_pop() {
    // Kuresel kapsam ASLA atilmaz: error() firlatiyor ve ust duzey
    // kurtarma dongusu ayni Parser ile devam ediyor; yigin bosalsaydi
    // sonraki her arama tanimsiz olurdu.
    if (decl_scopes_.size() > 1) decl_scopes_.pop_back();
}

void Parser::scope_declare(const std::string& name, bool is_const) {
    if (decl_scopes_.empty()) decl_scopes_.emplace_back();
    decl_scopes_.back().emplace_back(name, is_const);
}

bool Parser::name_is_const(const std::string& name) const {
    for (size_t i = decl_scopes_.size(); i-- > 0;) {
        const auto& scope = decl_scopes_[i];
        for (size_t j = scope.size(); j-- > 0;) {
            if (scope[j].first == name) return scope[j].second;  // EN ICTEKI kazanir
        }
    }
    return false;
}

void Parser::reject_const_write(const Token& name_tok) {
    if (!name_is_const(name_tok.value())) return;
    std::string m = std::string(tulpar::i18n::tr_en(
        "'", "'")) + name_tok.value() +
        tulpar::i18n::tr_en(
            "' bir 'const' ve yeniden atanamaz (satir ",
            "' is a 'const' and cannot be reassigned (line ");
    m += std::to_string(name_tok.line());
    m += ")";
    error(m);
}

const Token& Parser::current() const {
    if (position_ >= tokens_.size()) {
        return tokens_.back(); // Return EOF token
    }
    return tokens_[position_];
}

const Token& Parser::peek(int offset) const {
    size_t peek_pos = position_ + offset;
    if (peek_pos >= tokens_.size()) {
        return tokens_.back();
    }
    return tokens_[peek_pos];
}

void Parser::advance() {
    if (position_ < tokens_.size() - 1) {
        position_++;
    }
}

bool Parser::match(TulparTokenType type) {
    if (check(type)) {
        advance();
        return true;
    }
    return false;
}

bool Parser::check(TulparTokenType type) const {
    if (is_at_end()) return false;
    return current().type() == type;
}

Token Parser::expect(TulparTokenType type, const std::string& error_msg) {
    if (!check(type)) {
        // For "expected X after Y" failures, the user wrote Y on line N
        // and forgot X. The current token has already moved past the
        // gap (typically to the start of the next statement on line N+1),
        // so reporting `current().line()` shows the user the wrong line.
        // Prefer the previously-consumed token's line: that's where Y
        // actually ends, which matches the user's mental model of
        // "I forgot a `;` on this line".
        int err_line = current().line();
        if (position_ > 0) {
            int prev_line = tokens_[position_ - 1].line();
            if (prev_line > 0) err_line = prev_line;
        }
        // AYRILMIŞ KELİME ÇARPMASI: bir ad beklenirken elimizde bir anahtar
        // kelime varsa, sebebi söylemek gerekiyor. Genel "ad bekleniyordu"
        // mesajı bu durumda yanıltıcı — kullanıcı adı YAZMIŞ oluyor, ama o
        // ad dilin bir anahtar kelimesi (`tip`, `len`, `icinde`, `don`,
        // `dene`, `move`...). Bu oturumda üç kez yaşandı ve her seferinde
        // yanlış yere bakıldı, çünkü mesaj sorunu değil belirtisini
        // anlatıyordu.
        if (type == TOKEN_IDENTIFIER && !check(TOKEN_IDENTIFIER)) {
            const std::string &lex = current().value();
            if (!lex.empty() && (std::isalpha((unsigned char)lex[0]) ||
                                 lex[0] == '_')) {
                // Mesaj `tr_en` üzerinden: taban metni localization.cpp'nin
                // tam-eşleşme tablosuna sokmak yerine burada kuruluyor,
                // çünkü suçlu kelime değişken.
                std::string m = std::string(tulpar::i18n::tr_en(
                    "ayrilmis kelime ad olarak kullanilamaz: '",
                    "reserved word cannot be used as a name: '"));
                m += lex;
                m += tulpar::i18n::tr_en("' (baska bir ad sec)",
                                         "' (choose another name)");
                error(m + " at line " + std::to_string(err_line));
                return current();
            }
        }
        error(error_msg + " at line " + std::to_string(err_line));
    }
    Token tok = current();
    advance();
    return tok;
}

bool Parser::is_at_end() const {
    return current().type() == TOKEN_EOF;
}

// Source/filename context borrowed from the host (compiler driver) so
// parser diagnostics can render a Rust-style excerpt without changing
// the C++ Parser API. Single-threaded compilation, so a process-global
// is safe.
namespace {
const char *g_parser_source_text = nullptr;
const char *g_parser_source_filename = nullptr;
// Set whenever Parser::error fires; checked in parser_parse() so that a
// recoverable parse error (which used to silently produce a partial AST
// that codegen happily processed) now causes the parse to fail outright.
int g_parser_error_count = 0;
// When non-zero, Parser::error skips the pretty-render step. Used by the
// typeinfer pre-pass: it parses the source for AST shape but the AOT
// pipeline parses again right after with proper filename context, so
// printing the same error twice is just noise. The catch in
// typeinfer_warn.cpp silently drops the exception either way.
int g_parser_quiet = 0;
}

extern "C" void parser_set_diagnostic_context(const char *source_text,
                                              const char *source_filename) {
    g_parser_source_text = source_text;
    g_parser_source_filename = source_filename;
    g_parser_error_count = 0;
    // Sozcukleyici hatalari da ayni dosya adini bassin (oyun geri bildirimi
    // #4) ve LSP tanisi hangi dosyaya ait oldugunu tasisin.
    tulpar::diag_set_file(source_filename);
}

extern "C" void parser_set_quiet(int quiet) {
    g_parser_quiet = quiet ? 1 : 0;
    tulpar::diag_set_quiet(quiet != 0);  // sozcukleyici de sussun
}

// K056: import edilen modulu ayristiran cagiran (AOT, typeinfer) baglami
// modulun kendisine cevirip sonra geri koyabilsin — yoksa modulun hatasi
// `(stdin):2` ya da ANA dosyanin adi ve satiriyla basiliyordu.
extern "C" void parser_get_diagnostic_context(const char **source_text,
                                              const char **source_filename) {
    if (source_text) *source_text = g_parser_source_text;
    if (source_filename) *source_filename = g_parser_source_filename;
}
extern "C" int parser_get_quiet(void) { return g_parser_quiet; }

extern "C" int parser_get_error_count(void) { return g_parser_error_count; }

// Render a Rust-style multi-line parse error. Mirrors the AOT codegen's
// `report_codegen_error` so user-facing diagnostics look uniform whether
// the failure happens during parse or codegen. `caret_token` is the
// substring on the indicated line that the caret should underline; pass
// null/empty to skip the caret. `hint` is optional. `column_hint` (1-based)
// disambiguates the caret when the same lexeme appears multiple times on
// the line; pass <=0 to fall back to first-occurrence search.
// An error at EOF carries the lexer's line counter, which has already been
// bumped past a trailing newline — so it points one line beyond the last
// line that has any content (rendering an empty phantom excerpt). Clamp the
// reported line to the last line that actually contains a character.
static int clamp_line_to_source(int line) {
    if (!g_parser_source_text || line <= 1) return line;
    int cur = 1;
    int last_content = 1;
    for (const char *p = g_parser_source_text; *p; p++) {
        if (*p == '\n') {
            cur++;
        } else if (*p != '\r') {
            last_content = cur;
        }
    }
    return line > last_content ? last_content : line;
}

static void render_parse_error_pretty(int line, const std::string& message,
                                      const char *caret_token,
                                      const char *hint,
                                      int column_hint = 0) {
    line = clamp_line_to_source(line);
    // LSP / structured-collection mode: push a record and skip stderr
    // entirely so the JSON-RPC transport stays clean.
    if (tulpar::diag_sink_active()) {
        int col = column_hint > 0 ? column_hint : 1;
        int len = (caret_token && *caret_token) ? (int)std::strlen(caret_token) : 0;
        tulpar::diag_sink_push(line, col, len, "error", message.c_str(), hint);
        return;
    }
    std::fprintf(stderr, "%s: %s\n",
                 tulpar::i18n::tr_en("hata", "error"),
                 message.c_str());
    if (g_parser_source_filename && *g_parser_source_filename) {
        std::fprintf(stderr, "  --> %s:%d\n", g_parser_source_filename, line);
    } else {
        std::fprintf(stderr, "  --> (stdin):%d\n", line);
    }
    if (g_parser_source_text) {
        const char *src = g_parser_source_text;
        int cur_line = 1;
        const char *line_start = src;
        while (*src && cur_line < line) {
            if (*src == '\n') {
                cur_line++;
                line_start = src + 1;
            }
            src++;
        }
        const char *line_end = line_start;
        while (*line_end && *line_end != '\n' && *line_end != '\r') line_end++;
        std::fprintf(stderr, "    |\n");
        std::fprintf(stderr, "%3d | %.*s\n", line,
                     (int)(line_end - line_start), line_start);
        if (caret_token && *caret_token) {
            int line_len = (int)(line_end - line_start);
            int caret_len = (int)std::strlen(caret_token);
            int caret_col = -1;
            for (int i = 0; i + caret_len <= line_len; i++) {
                if (std::memcmp(line_start + i, caret_token, caret_len) == 0) {
                    caret_col = i;
                    break;
                }
            }
            if (caret_col >= 0) {
                std::fprintf(stderr, "    | ");
                for (int i = 0; i < caret_col; i++) std::fputc(' ', stderr);
                for (int i = 0; i < caret_len; i++) std::fputc('^', stderr);
                std::fputc('\n', stderr);
            }
        }
    }
    if (hint && *hint) {
        std::fprintf(stderr, "    = %s: %s\n",
                     tulpar::i18n::tr_en("ipucu", "hint"), hint);
    }
}

// FIRLATMAYAN ayristirma hatasi: deyim zaten tam ayristi, yalniz anlami
// gecersiz (ornegin yinelenen tanim). Hata sayaci artar — derleme durur —
// ama panik kurtarmasi bir sonraki deyimi yutmaz.
static void report_soft_parse_error(int line, const std::string& message,
                                    const char *caret, const char *hint) {
    g_parser_error_count++;
    if (g_parser_quiet) return;
    render_parse_error_pretty(line,
                              std::string(tulpar::i18n::tr_en("ayrıştırma hatası: ",
                                                              "parse error: ")) +
                                  message,
                              caret, hint);
}

void Parser::error(const std::string& message) {
    g_parser_error_count++;
    // The legacy Parser::error is invoked from inside parse_* helpers;
    // expect() builds the message as "<expectation> at line N", so we
    // try to recover the line and the offending token text for caret
    // rendering. Fall back to the classic one-liner if we can't.
    int line = current().line();
    std::string clean = message;
    auto pos = clean.find(" at line ");
    if (pos != std::string::npos) {
        // Embedded "at line N" — prefer it. expect() now passes the
        // previous-token line for "expected X after Y" errors, which
        // matches where the user actually forgot the construct rather
        // than where the parser's cursor ended up.
        const char *p = message.c_str() + pos + 9;  // strlen(" at line ")
        int parsed = 0;
        while (*p >= '0' && *p <= '9') {
            parsed = parsed * 10 + (*p - '0');
            p++;
        }
        if (parsed > 0) line = parsed;
        clean = clean.substr(0, pos);
    }
    // Localize the bare expectation ("Expected ';' after expression",
    // "Invalid integer literal", ...) before composing the prefixed line.
    // tr_for_en is a no-op on non-Turkish locales, so callers can keep
    // passing English strings.
    clean = tulpar::i18n::tr_for_en(clean.c_str());
    // Best-effort caret token: the lexeme of the current token (the one
    // we choked on). Empty for EOF/punctuation we can't render meaningfully.
    std::string lexeme;
    int column = 0;
    if (!is_at_end()) {
        const Token &t = current();
        lexeme = t.value();
        column = t.column();
    }
    const char *caret = lexeme.empty() ? nullptr : lexeme.c_str();
    std::string prefix = tulpar::i18n::tr_en("ayrıştırma hatası: ",
                                              "parse error: ");
    const char *hint = tulpar::i18n::tr_en(
        "sözdiziminde bir eksiklik var — beklenen yapıyı kontrol edin",
        "syntax is incomplete — check the expected construct");
    if (!g_parser_quiet) {
        render_parse_error_pretty(line, prefix + clean, caret, hint, column);
    }
    throw std::runtime_error(message);
}

// Oncelik merdiveni — BUYUK olan SIKI baglar.
//
// Bit islemleri eklenince butun basamaklar kaydi (eskiden `||`=1 … `*`=6).
// Sira C ailesinin sirasi ve bu bir TERCIH DEGIL, ZORUNLULUK: bu dilin
// shader alt kumesi GLSL'e ceviriliyor (tulpar-engine: docs/FAZ8.md, Secenek C) ve
// GLSL de C onceligini kullaniyor. Baska bir sira secseydik ayni metin iki
// tarafta iki farkli sey hesaplardi — ve fark ancak calisma zamaninda
// gorulurdu.
//
// C'nin bilinen carpikligi da aynen geliyor: `&`/`^`/`|` KARSILASTIRMADAN
// GEVSEK baglar, yani `a & b == c` -> `a & (b == c)`. Bunu "duzeltmek"
// GLSL ile ayrisma demek olurdu. Test: tests/bit_islemleri.test.tpr
// "oncelik" bolumu bu satirlari sayiyla kanitliyor.
namespace {
// `|`in onceligi — match kolu ayraci ile ayni karakter oldugu icin desen
// ayristirmasinda TABAN olarak kullaniliyor (bkz. parse_primary/match).
constexpr int kPrecBitOr = 3;

// `&=` ailesi ve karsilik gelen ikili islec.
// Dizi tipi mi (baslaticisiz bildirimde varsayilan deger uretmek icin).
static bool is_array_type(DataType t) {
    return t == TYPE_ARRAY || t == TYPE_ARRAY_INT || t == TYPE_ARRAY_FLOAT ||
           t == TYPE_ARRAY_STR || t == TYPE_ARRAY_BOOL || t == TYPE_ARRAY_JSON;
}

// `T[N]` bildiriminin eleman varsayilani. Tip bilinmiyorsa null: uzunluk yine
// dogru olur, eleman sonradan atanir.
static std::unique_ptr<ASTNode> zero_literal_for(DataType arr, SourceLocation loc) {
    switch (arr) {
    case TYPE_ARRAY_INT: return std::make_unique<ASTNode>(IntLiteral(0, loc));
    case TYPE_ARRAY_FLOAT: return std::make_unique<ASTNode>(FloatLiteral(0.0, loc));
    case TYPE_ARRAY_STR: return std::make_unique<ASTNode>(StringLiteral("", loc));
    case TYPE_ARRAY_BOOL: return std::make_unique<ASTNode>(BoolLiteral(false, loc));
    default: return std::make_unique<ASTNode>(NullLiteral(loc));
    }
}


bool is_bitwise_compound(TulparTokenType t) {
    return t == TOKEN_BIT_AND_EQUAL || t == TOKEN_BIT_OR_EQUAL ||
           t == TOKEN_BIT_XOR_EQUAL || t == TOKEN_SHIFT_LEFT_EQUAL ||
           t == TOKEN_SHIFT_RIGHT_EQUAL;
}

TulparTokenType bitwise_compound_base(TulparTokenType t) {
    switch (t) {
    case TOKEN_BIT_AND_EQUAL:    return TOKEN_BIT_AND;
    case TOKEN_BIT_OR_EQUAL:     return TOKEN_PIPE;
    case TOKEN_BIT_XOR_EQUAL:    return TOKEN_BIT_XOR;
    case TOKEN_SHIFT_LEFT_EQUAL: return TOKEN_SHIFT_LEFT;
    default:                     return TOKEN_SHIFT_RIGHT;
    }
}
}  // namespace

int Parser::get_precedence(TulparTokenType op) const {
    switch (op) {
        case TOKEN_OR: return 1;            // ||
        case TOKEN_AND: return 2;           // &&
        case TOKEN_PIPE: return kPrecBitOr; // |   (bit VEYA)
        case TOKEN_BIT_XOR: return 4;       // ^
        case TOKEN_BIT_AND: return 5;       // &
        case TOKEN_EQUAL:
        case TOKEN_NOT_EQUAL: return 6;
        case TOKEN_LESS:
        case TOKEN_GREATER:
        case TOKEN_LESS_EQUAL:
        case TOKEN_GREATER_EQUAL: return 7;
        case TOKEN_SHIFT_LEFT:
        case TOKEN_SHIFT_RIGHT: return 8;   // << >>  (toplamadan GEVSEK)
        case TOKEN_PLUS:
        case TOKEN_MINUS: return 9;
        case TOKEN_MULTIPLY:
        case TOKEN_DIVIDE:
        case TOKEN_MODULO: return 10;
        default: return 0;
    }
}

// ============================================================================
// Main Parse Method
// ============================================================================

std::unique_ptr<ASTNode> Parser::parse() {
    std::vector<std::unique_ptr<ASTNode>> statements;
    // `enum` tablosu bildirim sirasindan bagimsiz olsun diye ONCE token
    // dizisi taranir (bkz. parser.hpp'deki enum notu). Tuple imzalari da
    // ayni sebeple (bkz. tuple notu).
    prescan_enums();
    prescan_generic_structs();
    prescan_tuple_sigs();
    // Ust duzey fonksiyon adi -> ilk tanimin satiri (K002, yinelenen tanim).
    std::unordered_map<std::string, int> top_fn_lines;

    while (!is_at_end()) {
        try {
            statements.push_back(parse_statement());
            // AYNI DOSYADA AYNI ADLI IKI FONKSIYON (K002, 2026-09-28): eskiden
            // ikincisi sessizce yutuluyordu — ilk tanim kazaniyor, `func
            // area(Rect)` + `func area(Circle)` ikisi de kabul, `c.area()`
            // Rect govdesini Circle verisiyle kosup 0 basiyordu. Tulpar'da
            // asiri yukleme yok; tipe gore ayri govde `func Tip.ad` yontemidir.
            // Korpusta (338 .tpr, 2026-09-28) yinelenen tanim 0 — kirilan yok.
            if (auto *fd = std::get_if<FunctionDecl>(&statements.back()->value)) {
                auto ins = top_fn_lines.emplace(fd->name, fd->loc.line);
                if (!ins.second) {
                    report_soft_parse_error(
                        fd->loc.line,
                        std::string(tulpar::i18n::tr_en("'", "function '")) + fd->name +
                            tulpar::i18n::tr_en("' fonksiyonu iki kez tanimlandi (ilki satir ",
                                                "' is defined twice (first at line ") +
                            std::to_string(ins.first->second) + ")",
                        ("func " + fd->name).c_str(),
                        tulpar::i18n::tr_en(
                            "asiri yukleme yok: birini yeniden adlandir; tipe gore ayri govde "
                            "icin `func Tip.ad(...)` yontemi yaz",
                            "no overloading: rename one; for a per-type body write a "
                            "`func Type.name(...)` method"));
                }
            }
            drain_pending(statements);
        } catch (const std::exception& e) {
            // Yarim kalmis bir coklu bildirimin ekleri sonraki deyime
            // yapismasin.
            pending_after_.clear();
            // Pretty diagnostic was already emitted by Parser::error(); we
            // just need to recover and keep parsing the rest of the file
            // so the user sees every parse error in a single run.
            //
            // Panic-mode synchronisation: walk forward until we see a
            // statement terminator (`;`, `}`) OR a token that begins a
            // new statement (type keyword, `func`, control keyword, ...).
            // Without the keyword sentinels, files that lack semicolons
            // entirely (a common failure mode while typing) get eaten
            // wholesale on the first error and only one diagnostic ever
            // surfaces. With them, every malformed line yields its own
            // diagnostic, the way Python or Rust handle parse failures.
            (void)e;
            auto begins_statement = [](TulparTokenType t) {
                switch (t) {
                    case TOKEN_INT_TYPE:
                    case TOKEN_FLOAT_TYPE:
                    case TOKEN_STR_TYPE:
                    case TOKEN_BOOL_TYPE:
                    case TOKEN_ARRAY_TYPE:
                    case TOKEN_ARRAY_INT:
                    case TOKEN_ARRAY_FLOAT:
                    case TOKEN_ARRAY_STR:
                    case TOKEN_ARRAY_BOOL:
                    case TOKEN_ARRAY_JSON:
                    case TOKEN_JSON_TYPE:
                    case TOKEN_VAR:
                    case TOKEN_FUNC:
                    case TOKEN_IF:
                    case TOKEN_WHILE:
                    case TOKEN_FOR:
                    case TOKEN_RETURN:
                    case TOKEN_BREAK:
                    case TOKEN_CONTINUE:
                    case TOKEN_IMPORT:
                    case TOKEN_TRY:
                    case TOKEN_THROW:
                    case TOKEN_TYPE_KW:
                    case TOKEN_ENUM:
                        return true;
                    default:
                        return false;
                }
            };
            while (!is_at_end() && current().type() != TOKEN_SEMICOLON &&
                   current().type() != TOKEN_RBRACE &&
                   !begins_statement(current().type())) {
                advance();
            }
            if (current().type() == TOKEN_SEMICOLON) {
                advance();
            } else if (current().type() == TOKEN_RBRACE) {
                // Move forward to avoid getting stuck on the same block terminator.
                advance();
            }
            // For statement-keyword sentinels, do NOT advance — the next
            // iteration of the outer loop's parse_statement() expects to
            // see the keyword as its first token.
        }
    }
    
    // Sentezlenmis tuple struct'lari programin BASINA (P0.1): codegen Pass
    // 0.0 ust duzey TypeDecl'leri sirasindan bagimsiz kaydediyor ama typeinfer
    // ve LSP'nin de bildirimden once gormesi icin en basta durmalari en
    // guvenlisi. Ada gore sirali: cikti belirlenimli.
    if (!synth_tuple_structs_.empty()) {
        std::vector<std::string> names;
        for (const auto& kv : synth_tuple_structs_) names.push_back(kv.first);
        std::sort(names.begin(), names.end());
        std::vector<std::unique_ptr<ASTNode>> with_tuples;
        for (const auto& nm : names) {
            TypeDecl td(nm, SourceLocation(1, 1));
            const auto& elems = synth_tuple_structs_[nm];
            for (size_t i = 0; i < elems.size(); i++) {
                td.field_names.push_back("_" + std::to_string(i));
                td.field_types.push_back(elems[i].type);
                td.field_custom_types.push_back(elems[i].custom);
                td.field_defaults.push_back(nullptr);
            }
            with_tuples.push_back(std::make_unique<ASTNode>(std::move(td)));
        }
        for (auto& s : statements) with_tuples.push_back(std::move(s));
        statements = std::move(with_tuples);
    }
    auto program = std::make_unique<ASTNode>(Program(std::move(statements)));
    return program;
}

// ============================================================================
// Statement Parsing
// ============================================================================

// Bu deyimin derinlik-0 `;`'inden hemen onceki token `?` ise onun konumu.
size_t Parser::find_statement_qmark() const {
    // Bilesik deyim (if/while/for) `?` tasiyamaz; govdesindeki `?;` ic
    // parse_statement'te bulunur, parantezsiz govdede reject_pending reddeder.
    if (position_ < tokens_.size()) {
        const TulparTokenType h = tokens_[position_].type();
        if (h == TOKEN_IF || h == TOKEN_WHILE || h == TOKEN_FOR) return std::string::npos;
    }
    int depth = 0;
    for (size_t i = position_; i + 1 < tokens_.size(); i++) {
        const TulparTokenType t = tokens_[i].type();
        if (t == TOKEN_LPAREN || t == TOKEN_LBRACKET || t == TOKEN_LBRACE) depth++;
        else if (t == TOKEN_RPAREN || t == TOKEN_RBRACKET || t == TOKEN_RBRACE) {
            if (--depth < 0) return std::string::npos;
            // `if (..) { ... }` gibi govdeli deyim `}` ile biter; sonraki
            // deyimin `?;`'sini bu deyime mal etme.
            if (t == TOKEN_RBRACE && depth == 0) return std::string::npos;
        } else if (t == TOKEN_SEMICOLON && depth == 0) {
            return (i > position_ && tokens_[i - 1].type() == TOKEN_QUESTION) ? i - 1
                                                                             : std::string::npos;
        } else if (t == TOKEN_EOF) {
            return std::string::npos;
        }
    }
    return std::string::npos;
}

std::unique_ptr<ASTNode> Parser::parse_propagating_statement(size_t qpos) {
    SourceLocation L(current().line(), current().column());
    const int qline = tokens_[qpos].line();
    // FIRLATMAYAN hata: firlatsaydi panik kurtarmasi imleci yerinde birakir ve
    // ayni `?;` her turda yeniden bulunurdu (olculdu: sonsuz dongu). Deyim
    // yine ayristirilir; hata sayildigi icin kodgen kosmaz.
    if (function_depth_ == 0)
        report_soft_parse_error(
            qline,
            tulpar::i18n::tr_en(
                "'?' yalniz fonksiyon govdesinde kullanilabilir (hata donusu yayar)",
                "'?' can only be used inside a function body (it propagates an error return)"),
            "?",
            tulpar::i18n::tr_en("fonksiyon icine al ya da `ac(...)` ile ac",
                                "move it into a function or unwrap with `unwrap(...)`"));
    // `?`'i gecici olarak `;` yap: deyim normal ayristirilir ve orada biter;
    // gercek `;` hemen ardindan tuketilir.
    const Token saved = tokens_[qpos];
    tokens_[qpos] = Token(TOKEN_SEMICOLON, ";", saved.line(), saved.column());
    in_propagation_ = true;
    std::unique_ptr<ASTNode> st;
    try {
        st = parse_statement();
    } catch (...) {
        tokens_[qpos] = saved;
        in_propagation_ = false;
        throw;
    }
    tokens_[qpos] = saved;
    in_propagation_ = false;
    expect(TOKEN_SEMICOLON, "Expected ';' after '?'");

    auto kabul = [](const std::unique_ptr<ASTNode>& e) {
        return e && (std::holds_alternative<FunctionCall>(e->value) ||
                     std::holds_alternative<Identifier>(e->value) ||
                     std::holds_alternative<ArrayAccess>(e->value));
    };
    auto hata_kab = [&](const char* where) {
        report_soft_parse_error(
            qline,
            std::string(tulpar::i18n::tr_en(
                "'?' bir cagrinin, degiskenin ya da erisimin sonuna yazilir (",
                "'?' must follow a call, a variable or an access (")) + where + ")",
            "?",
            tulpar::i18n::tr_en("`var r = ifade; var x = r?;` diye ikiye bol",
                                "split it: `var r = expr; var x = r?;`"));
    };
    const std::string tmp = "__sonuc" + std::to_string(sonuc_tmp_counter_++);
    auto ident = [&](void) { return std::make_unique<ASTNode>(Identifier(tmp, L)); };
    auto field = [&](const char* k) {
        return std::make_unique<ASTNode>(
            ArrayAccess(ident(), std::make_unique<ASTNode>(StringLiteral(k, L)), L));
    };
    std::unique_ptr<ASTNode> expr;
    auto& v = st->value;
    if (auto* vd = std::get_if<VariableDecl>(&v)) {
        if (!kabul(vd->initializer)) { hata_kab("bildirim / declaration"); return st; }
        expr = std::move(vd->initializer);
        vd->initializer = field("deger");
    } else if (auto* as = std::get_if<Assignment>(&v)) {
        if (!kabul(as->value)) { hata_kab("atama / assignment"); return st; }
        expr = std::move(as->value);
        as->value = field("deger");
    } else if (auto* rs = std::get_if<ReturnStatement>(&v)) {
        if (!kabul(rs->value)) { hata_kab("return"); return st; }
        expr = std::move(rs->value);
        rs->value = field("deger");
    } else if (kabul(st)) {
        expr = std::move(st);
        st.reset();
    } else {
        hata_kab("deyim / statement");
        return st;
    }
    // var __sonucN = E;  if (!__sonucN["tamam"]) { return __sonucN; }  <deyim>
    auto decl = std::make_unique<ASTNode>(VariableDecl(tmp, TYPE_UNKNOWN, std::move(expr), L));
    std::vector<std::unique_ptr<ASTNode>> ret;
    ret.push_back(std::make_unique<ASTNode>(ReturnStatement(ident(), L)));
    pending_after_.push_back(std::make_unique<ASTNode>(IfStatement(
        std::make_unique<ASTNode>(UnaryOp(field("tamam"), TOKEN_BANG, L)),
        std::make_unique<ASTNode>(Block(std::move(ret), L)), nullptr, L)));
    if (st) pending_after_.push_back(std::move(st));
    return decl;
}

std::unique_ptr<ASTNode> Parser::parse_statement() {
    if (!in_propagation_) {
        const size_t q = find_statement_qmark();
        if (q != std::string::npos) return parse_propagating_statement(q);
    }
    // Variable declaration
    if (check(TOKEN_INT_TYPE) || check(TOKEN_FLOAT_TYPE) ||
        check(TOKEN_STR_TYPE) || check(TOKEN_BOOL_TYPE) ||
        check(TOKEN_ARRAY_TYPE) || check(TOKEN_ARRAY_INT) ||
        check(TOKEN_ARRAY_FLOAT) || check(TOKEN_ARRAY_STR) ||
        check(TOKEN_ARRAY_BOOL) || check(TOKEN_ARRAY_JSON) ||
        check(TOKEN_JSON_TYPE) || check(TOKEN_VAR) || check(TOKEN_CONST)) {
        // G1 istisnasi: `int(x)` bir DONUSUM CAGRISIDIR, bildirim degil.
        // Bu satir olmadan `int(deger);` deyimi parse_variable_decl'e
        // gider ve "degisken adi bekleniyordu" hatasi verirdi.
        if (!(peek().type() == TOKEN_LPAREN &&
              (check(TOKEN_INT_TYPE) || check(TOKEN_FLOAT_TYPE) ||
               check(TOKEN_STR_TYPE) || check(TOKEN_BOOL_TYPE)))) {
            return parse_variable_decl();
        }
    }

    // Custom type variable declaration: <TypeName> <varName> ...
    // `[]` / `[N]` sonekli bicim de burada: `Point[] ps;`, `mat4[3] m;`.
    // Once yalniz "IDENT IDENT" sinaniyordu, yani `Point[] ps;` ifade
    // deyimi sanilip ayristirma hatasi veriyordu.
    if (check(TOKEN_IDENTIFIER) && peek().type() == TOKEN_IDENTIFIER) {
        return parse_variable_decl();
    }
    // `Kutu<int> k;` — jenerik struct ornegi (ad on taramada jenerik struct).
    if (check(TOKEN_IDENTIFIER) && peek().type() == TOKEN_LESS &&
        generic_structs_.count(current().value())) {
        return parse_variable_decl();
    }
    // `g.Point p;` / `g.Point[] ps;` — takma adli modulun tipi (K013). Eskiden
    // ifade deyimi sanilip "ifadeden sonra ';' bekleniyordu" veriyordu.
    if (qualified_type_at(0)) {
        int k = 3;
        while (peek(k).type() == TOKEN_LBRACKET) {
            if (peek(k + 1).type() == TOKEN_RBRACKET) { k += 2; continue; }
            if (peek(k + 1).type() == TOKEN_INT_LITERAL && peek(k + 2).type() == TOKEN_RBRACKET) {
                k += 3;
                continue;
            }
            break;
        }
        if (peek(k).type() == TOKEN_IDENTIFIER) return parse_variable_decl();
    }
    if (check(TOKEN_IDENTIFIER) && peek().type() == TOKEN_LBRACKET) {
        // Ileri bakis: IDENT ( '[' ']' | '[' SAYI ']' )+ IDENT
        // KASITLI DAR: koseli parantez icinde yalniz BOSLUK ya da TAMSAYI
        // SABITI kabul ediliyor. `arr[i] = 5;` ve `ents[i].area();` boylece
        // bildirim sanilmiyor.
        int k = 1;
        bool saw_group = false;
        while (peek(k).type() == TOKEN_LBRACKET) {
            if (peek(k + 1).type() == TOKEN_RBRACKET) { k += 2; saw_group = true; continue; }
            if (peek(k + 1).type() == TOKEN_INT_LITERAL &&
                peek(k + 2).type() == TOKEN_RBRACKET) { k += 3; saw_group = true; continue; }
            break;
        }
        if (saw_group && peek(k).type() == TOKEN_IDENTIFIER) {
            return parse_variable_decl();
        }
    }
    
    // Fonksiyon nitelikleri (K038/K041): `@frame func ...`, `@no_alloc func ...`.
    if (check(TOKEN_AT)) {
        return parse_attributed_function();
    }

    // Function declaration (optionally prefixed with `async`)
    if (check(TOKEN_FUNC)) {
        return parse_function_decl();
    }
    if (check(TOKEN_ASYNC)) {
        advance(); // consume `async`
        if (!check(TOKEN_FUNC)) {
            error("'async' yalnizca bir fonksiyon tanimindan once gelebilir / "
                  "'async' may only precede a function declaration");
        }
        auto fn = parse_function_decl();
        if (fn && std::holds_alternative<FunctionDecl>(fn->value)) {
            std::get<FunctionDecl>(fn->value).is_async = true;
        }
        return fn;
    }
    
    // Type declaration
    if (check(TOKEN_TYPE_KW)) {
        return parse_type_decl();
    }
    // `enum Ad { ... }` (P0.2)
    if (check(TOKEN_ENUM)) {
        return parse_enum_decl();
    }
    
    // Control flow
    if (check(TOKEN_IF)) {
        return parse_if_statement();
    }
    if (check(TOKEN_WHILE)) {
        return parse_while_loop();
    }
    if (check(TOKEN_FOR)) {
        // Need to distinguish for vs for-in
        return parse_for_loop();
    }
    // Statement-position match (`match x { ... }`). Block-like: ends with
    // `}`, so no trailing `;` is required (mirrors if/while). A trailing
    // `;` is tolerated for the expression-statement style.
    if (check(TOKEN_MATCH)) {
        auto m = parse_expression();
        match(TOKEN_SEMICOLON);
        return m;
    }
    if (check(TOKEN_RETURN)) {
        return parse_return_statement();
    }
    if (check(TOKEN_BREAK)) {
        return parse_break_statement();
    }
    if (check(TOKEN_CONTINUE)) {
        return parse_continue_statement();
    }
    if (check(TOKEN_TRY)) {
        return parse_try_catch();
    }
    if (check(TOKEN_THROW)) {
        return parse_throw_statement();
    }
    if (check(TOKEN_IMPORT)) {
        return parse_import_statement();
    }
    
    // Block
    if (check(TOKEN_LBRACE)) {
        return parse_block();
    }
    
    // Expression statement
    return parse_expression_statement();
}

static std::string enum_variant_text(const std::string& enum_name, const std::string& member,
                                     const std::vector<Parser::EnumPayload>& payload);

std::unique_ptr<ASTNode> Parser::parse_variable_decl() {
    SourceLocation loc(current().line(), current().column());

    // `const` oneki (G5). `const var x = ...` ve `const int x = ...` ikisi de
    // gecerli; tip zorunlu DEGIL.
    const bool is_const = match(TOKEN_CONST);

    // TIPSIZ BICIM: `const x = 3;` — `var` gibi cikarimli.
    //
    // Bu dal SART: `const` sonrasi dogrudan parse_type cagrilsaydi tanimsiz
    // bir tanimlayici TYPE_CUSTOM olarak YUTULUR ve degisken adi `=`
    // uzerinde aranirdi ("Expected variable name"). Olculdu — ilk yazimda
    // tam olarak bu oldu. Ayirt etme tek token ileri bakisla kesin:
    // tipli bicimde adi bir TANIMLAYICI izler (`const Point p = ...`),
    // tipsiz bicimde ise dogrudan `=` gelir.
    if (is_const && check(TOKEN_IDENTIFIER) &&
        peek().type() == TOKEN_ASSIGN) {
        Token cname = current();
        advance();                      // ad
        advance();                      // '='
        auto cinit = parse_expression();
        expect(TOKEN_SEMICOLON, "Expected ';' after variable declaration");
        scope_declare(cname.value(), true);
        VariableDecl cvd(cname.value(), TYPE_UNKNOWN, std::move(cinit), loc);
        cvd.is_const = true;
        return std::make_unique<ASTNode>(std::move(cvd));
    }

    // Capture custom-type identifier (`Point p;`) before parse_type
    // consumes it. Builtin types like `int`/`str` come in as their own
    // tokens, so this snapshot only matters for the TOKEN_IDENTIFIER
    // path inside parse_type that returns TYPE_CUSTOM.
    std::optional<std::string> custom_type_name;
    if (check(TOKEN_IDENTIFIER)) {
        custom_type_name = current().value();
    }

    // Parse type
    DataType type = parse_type();
    const std::vector<DataType> var_generic_args = last_type_generic_args_;
    if (type == TYPE_CUSTOM && !var_generic_args.empty()) custom_type_name = last_type_custom_name_;
    if (last_type_qualified_ && type == TYPE_CUSTOM) custom_type_name = last_type_custom_name_;  // K013
    const std::optional<std::string> enum_t = last_type_enum_name_;  // K027
    const DataType row_type = type == TYPE_ARRAY ? last_type_row_ : TYPE_UNKNOWN;
    const int fixed_n = last_fixed_array_n_;  // `T[N]` ise N, degilse 0
    // `Dusman[] d` — eleman struct adi (P1.1). parse_type `[]` sonekiyle
    // TYPE_ARRAY'e dusuyor ve asagida custom_type_name sifirlaniyor; eleman
    // adini ayrica tasiyoruz.
    const std::optional<std::string> elem_custom =
        is_array_type(type) ? last_type_custom_name_ : std::nullopt;

    // Only keep the captured name when the parser actually resolved
    // to a custom type — otherwise `int x;` would store the spurious
    // "int" identifier we never used.
    if (type != TYPE_CUSTOM) custom_type_name.reset();

    // Parse variable name
    Token name_tok = expect(TOKEN_IDENTIFIER, "Expected variable name");
    std::string name = name_tok.value();

    // COKLU DONUS BILDIRIMI (P0.1): `float dx, dz = f(...);`
    if (check(TOKEN_COMMA)) {
        return parse_tuple_var_decl(loc, type, custom_type_name, enum_t, name, is_const);
    }

    // Optional initializer
    std::unique_ptr<ASTNode> initializer = nullptr;
    if (match(TOKEN_ASSIGN)) {
        // Typed-struct literal: `Point p = { x: 1, y: 2 };` — parse with the
        // relaxed key syntax (bare identifiers OR string literals) so users
        // can write field names directly. Generic expression contexts still
        // route through parse_object_literal which only accepts string keys,
        // keeping any non-typed `{ ... }` parse behaviour unchanged.
        if (type == TYPE_CUSTOM && check(TOKEN_LBRACE)) {
            initializer = parse_struct_literal_init();
        } else {
            initializer = parse_expression();
        }
    }

    // BASLATICI ZORUNLU. `const int x;` sonradan atanamayacagi icin
    // kalici olarak 0'da kalirdi — sessiz ve anlamsiz. Acik hata veriyoruz.
    if (is_const && !initializer) {
        error(std::string(tulpar::i18n::tr_en(
                  "'const' bildirimi baslangic degeri ister: 'const int ",
                  "'const' declaration requires an initialiser: 'const int ")) +
              name +
              tulpar::i18n::tr_en(" = ...;'", " = ...;'"));
    }

    // Veri tasiyan enum'un "sifir"i yok; hangi uye oldugu soylenmeli.
    if (type == TYPE_CUSTOM && !initializer && custom_type_name && data_enum(*custom_type_name))
        error("'" + name + "'" +
              tulpar::i18n::tr_en(": veri tasiyan enum degiskeni baslangic degeri ister, or. ",
                                  ": a data-carrying enum variable needs an initial value, e.g. ") +
              enum_variant_text(*custom_type_name,
                                data_enum(*custom_type_name)->members[0].first,
                                data_enum(*custom_type_name)->payloads[0]));

    expect(TOKEN_SEMICOLON, "Expected ';' after variable declaration");

    // Tuple BUTUN olarak tek degiskene (K030, 2026-09-27): `var t = f();` ->
    // t sentezlenmis `__tup_...` struct'i; elemanlar `t._0`, `t._1`. Yalniz
    // `var` (tip yazilmamis): `int t = f();` hala hata — bir tuple int degil.
    // v1 bunu bilerek reddediyordu ("_0/_1 adlari dile sizmasin"); envanter
    // talebi `t._0` ile baglamayi istiyor, adlar Swift/Rust'in `t.0`ina en
    // yakin gecerli tanimlayici.
    if (initializer) {
        if (const std::vector<TupleElem>* sig = tuple_sig_of_call(initializer.get())) {
            if (type == TYPE_UNKNOWN && !custom_type_name) {
                type = TYPE_CUSTOM;
                custom_type_name = tuple_struct_name(*sig);
            } else {
                error("'" + name + "': coklu donus bu tipe baglanamaz; `var " + name +
                      " = f();` ya da `a, b = f();` yaz / a tuple result cannot bind to "
                      "this type; write `var " + name + " = f();` or `a, b = f();`"
                      " at line " + std::to_string(loc.line));
            }
        }
    }

    // Kayit ADIN ALINMASINDAN SONRA: `const int x = x;` icindeki sagdaki
    // `x` hala disaridaki x'tir; bu sira onu bozmuyor cunku baslatici
    // yukarida ayristi.
    scope_declare(name, is_const);

    // BASLATICISIZ DIZI BILDIRIMI ARTIK KULLANILABILIR BIR DIZI URETIYOR.
    // Once: `int[] a;` ve `int[4] a;` dizi DEGIL bir deger uretiyordu —
    // `len(a)` 0 donuyor ama `a[0] = 1` ve `push(a, 1)` CALISMA ZAMANINDA
    // "gecersiz hedef" ile dusuyordu. Derleyici kabul edip calisma zamani
    // reddediyordu: hata en gec noktada ve en anlamsiz mesajla cikiyordu.
    // Simdi baslatici SENTEZLENIYOR:
    //   `int[] a;`   -> `int[] a = [];`          (push ile buyur)
    //   `int[4] a;`  -> `int[4] a = [0,0,0,0];`  (N artik bir sey ifade ediyor)
    // Eleman varsayilani tipe gore: sayi 0, metin "", bool false, digeri null.
    // Ozel deger uretemedigimiz eleman tiplerinde bile UZUNLUK dogru olur,
    // yani `p[i] = ...` gecerli hale gelir — asil kazanc bu.
    if (!initializer && is_array_type(type)) {
        std::vector<std::unique_ptr<ASTNode>> elems;
        elems.reserve(fixed_n > 0 ? (size_t)fixed_n : 0u);
        for (int i = 0; i < fixed_n; i++) {
            elems.push_back(zero_literal_for(type, loc));
            // `Renk[4] rs;`: dolgu sifirlari kullanicinin yazdigi duz int degil
            // (K027 denetimi `Renk[]`e int[] yazilmis sanmasin).
            if (enum_t)
                if (auto* lit = std::get_if<IntLiteral>(&elems.back()->value)) lit->enum_name = *enum_t;
        }
        initializer = std::make_unique<ASTNode>(ArrayLiteral(std::move(elems), loc));
    }

    VariableDecl vd(name, type, std::move(initializer), loc);
    vd.custom_type = std::move(custom_type_name);
    vd.elem_custom_type = elem_custom;
    vd.row_type = row_type;
    vd.enum_type = enum_t;   // K027
    vd.generic_args = var_generic_args;
    vd.is_const = is_const;
    return std::make_unique<ASTNode>(std::move(vd));
}

// Varsayilan parametre degeri SABIT olmali: cagri yerinde yeniden kuruluyor,
// yani cagiranin kapsaminda anlami degisecek bir ad icermemeli.
static bool is_constant_default(const ASTNode* n) {
    if (!n) return false;
    const auto& v = n->value;
    if (std::holds_alternative<IntLiteral>(v) || std::holds_alternative<FloatLiteral>(v) ||
        std::holds_alternative<StringLiteral>(v) || std::holds_alternative<BoolLiteral>(v) ||
        std::holds_alternative<NullLiteral>(v))
        return true;
    if (const auto* u = std::get_if<UnaryOp>(&v))
        return u->op == TOKEN_MINUS && is_constant_default(u->operand.get());
    if (const auto* a = std::get_if<ArrayLiteral>(&v)) {
        for (const auto& e : a->elements)
            if (!is_constant_default(e.get())) return false;
        return true;
    }
    if (const auto* o = std::get_if<ObjectLiteral>(&v)) {
        for (const auto& f : o->fields)
            if (!is_constant_default(f.second.get())) return false;
        return true;
    }
    return false;
}

// Parametre adindan sonra `= <sabit>`. Varsayilanli parametreden sonra gelen
// her parametrenin de varsayilani olmali.
void Parser::parse_param_default(std::vector<Parameter>& parameters) {
    Parameter& par = parameters.back();
    const std::string at = " at line " + std::to_string(current().line());
    if (!match(TOKEN_ASSIGN)) {
        if (parameters.size() > 1 && parameters[parameters.size() - 2].default_value)
            error(std::string(tulpar::i18n::tr_en("varsayilanli parametreden sonra varsayilansiz parametre: '",
                                                  "parameter without a default after one with a default: '")) +
                  par.name + "'" + at);
        return;
    }
    if (function_depth_ > 0)
        error(std::string(tulpar::i18n::tr_en(
                  "ic fonksiyonun parametresi varsayilan deger alamaz (fonksiyonu ust duzeye tasiyin)",
                  "a nested function's parameter cannot have a default value (move the function to top level)")) + at);
    par.default_value = parse_expression();
    if (!is_constant_default(par.default_value.get()))
        error(std::string(tulpar::i18n::tr_en("varsayilan deger sabit olmali: '",
                                              "a default value must be a constant: '")) +
              par.name + "'" + at);
}

std::unique_ptr<ASTNode> Parser::parse_function_decl() {
    SourceLocation loc(current().line(), current().column());
    advance(); // consume 'func'
    
    // Function name
    Token name_tok = expect(TOKEN_IDENTIFIER, "Expected function name");
    std::string name = name_tok.value();

    // YONTEM: `func Tip.ad(...)` (K003, 2026-09-28). Govdede ortuk ilk
    // parametre `Tip self`; fonksiyonun adi `Tip.ad` — nokta tanimlayicida
    // gecemedigi icin kullanici fonksiyonlariyla CARPISAMAZ ve iki tipin
    // ayni adli yontemleri (`Rect.area`, `Circle.area`) yan yana yasar.
    // `r.area()` cagrisini kodgen alicinin STATIK struct tipine gore
    // `Rect.area(r)`ya cozer; `Rect.area(r)` acik bicimi de gecerli.
    std::optional<std::string> method_of;
    if (check(TOKEN_DOT)) {
        advance();  // '.'
        Token mname = expect(TOKEN_IDENTIFIER, "Expected method name after '.'");
        method_of = name;
        name = name + "." + mname.value();
    }

    // JENERIK: `func ad<T, U>(...)`. Kapsam govde bitene kadar acik: govdede
    // `T tmp = x;` de silinmis tiple ayristirilir. Hata firlatirsa (panik
    // kurtarmasi) kapsam yigini sizmasin diye RAII.
    std::vector<std::string> type_params;
    if (check(TOKEN_LESS)) type_params = parse_type_params();
    struct GenericScopeGuard {
        std::vector<std::vector<std::string>>& st;
        bool on;
        ~GenericScopeGuard() { if (on) st.pop_back(); }
    } generic_guard{generic_scopes_, !type_params.empty()};
    if (!type_params.empty()) generic_scopes_.push_back(type_params);

    // Parameters
    expect(TOKEN_LPAREN, "Expected '(' after function name");
    std::vector<Parameter> parameters;
    if (method_of) {
        Parameter self_par("self", TYPE_CUSTOM);
        self_par.custom_type = method_of;
        parameters.push_back(std::move(self_par));
    }

    if (!check(TOKEN_RPAREN)) {
        do {
            // Two accepted forms per parameter:
            //   typed:   `int a`, `MyType a`, `var a`
            //   untyped: `a`           (Python-style; same as `var a`)
            // We disambiguate with a single-token lookahead: a bare
            // identifier followed by `,` or `)` is the untyped form.
            // Anything else routes through parse_type() which knows how
            // to consume builtin and custom type names.
            // AYRILMIŞ KELİME PARAMETRE ADI OLARAK: `func indir(ad, metin)`
            // — `metin` dilde `str` demek, yani parse_type onu TİP sanıp
            // yutuyor ve hata ')' üzerinde "parametre adı bekleniyordu"
            // olarak çıkıyor. Suçlu kelime mesajda GEÇMİYORDU; bu oturumda
            // dördüncü kez aynı tuzağa düşüldü.
            //
            // Ayrım net: bir parametre yerinde duran, tanımlayıcı OLMAYAN
            // ama harfle başlayan bir kelimeyi hemen ',' ya da ')' izliyorsa
            // ortada tip yoktur — kullanıcı onu AD olarak yazmıştır.
            // (`func f(int)` de buraya düşer ve orada da doğru mesaj bu:
            // tipten sonra ad gerekiyor, `int` ad olamaz.)
            if (!check(TOKEN_IDENTIFIER) &&
                (peek(1).type() == TOKEN_COMMA ||
                 peek(1).type() == TOKEN_RPAREN)) {
                const std::string &lex = current().value();
                if (!lex.empty() && (std::isalpha((unsigned char)lex[0]) ||
                                     lex[0] == '_')) {
                    std::string m = std::string(tulpar::i18n::tr_en(
                        "ayrilmis kelime parametre adi olamaz: '",
                        "reserved word cannot be a parameter name: '"));
                    m += lex;
                    m += tulpar::i18n::tr_en("' (baska bir ad sec)",
                                             "' (choose another name)");
                    error(m + " at line " +
                          std::to_string(current().line()));
                }
            }
            bool untyped = check(TOKEN_IDENTIFIER) &&
                           (peek(1).type() == TOKEN_COMMA ||
                            peek(1).type() == TOKEN_ASSIGN ||
                            peek(1).type() == TOKEN_RPAREN);
            if (untyped) {
                Token param_name = current();
                advance();
                parameters.emplace_back(param_name.value(), TYPE_UNKNOWN);
            } else {
                // Capture the identifier value before parse_type() consumes
                // it; same trick as parse_variable_decl. parse_type() returns
                // TYPE_CUSTOM for any identifier-shaped type but discards
                // the actual name, so without this snapshot the AST loses
                // which struct (`Point`, `Box`, ...) the param refers to —
                // and the AOT codegen can't decide between struct-pointer
                // ABI and the boxed VMValue ABI.
                std::optional<std::string> param_custom_type;
                if (check(TOKEN_IDENTIFIER)) {
                    param_custom_type = current().value();
                }
                DataType param_type = parse_type();
                if (last_type_qualified_ && param_type == TYPE_CUSTOM) param_custom_type = last_type_custom_name_;  // K013
                if (param_type != TYPE_CUSTOM) param_custom_type.reset();
                Token param_name = expect(TOKEN_IDENTIFIER,
                                          "Expected parameter name");
                Parameter par(param_name.value(), param_type);
                par.generic = last_type_generic_;
                if (!par.generic.empty()) param_custom_type.reset();
                par.custom_type = std::move(param_custom_type);
                par.enum_type = last_type_enum_name_;   // K027
                par.row_type = last_type_row_;
                par.elem_custom_type = is_array_type(param_type) ? last_type_custom_name_ : std::nullopt;  // `Dusman[] d` (P1.1)
                parameters.push_back(std::move(par));
            }
            parse_param_default(parameters);
        } while (match(TOKEN_COMMA));
    }

    expect(TOKEN_RPAREN, "Expected ')' after parameters");

    if (method_of) {
        // `self` ortuk; ikinci bir `self` parametresi govdede birini gizlerdi.
        // Sozdizimi tam ayristi; hatalar FIRLATMADAN (panik kurtarmasi
        // govdeyi ust duzey deyim sanip gurultu basmasin).
        for (size_t i = 1; i < parameters.size(); i++) {
            if (parameters[i].name == "self") {
                report_soft_parse_error(
                    name_tok.line(),
                    std::string(tulpar::i18n::tr_en(
                        "yontemde 'self' ortuk ilk parametredir, yeniden bildirilemez: '",
                        "'self' is the implicit first parameter of a method and cannot be "
                        "redeclared: '")) + name + "'",
                    "self",
                    tulpar::i18n::tr_en("parametreyi yeniden adlandir; alici `self` ile okunur",
                                        "rename the parameter; the receiver is `self`"));
            }
        }
        // Enum ayristiricida int'e katlaniyor; alicinin statik tipi `int`
        // olur ve yontem hicbir zaman bulunamazdi — sessiz degil, burada soyle.
        if (is_enum_name(*method_of)) {
            report_soft_parse_error(
                name_tok.line(),
                std::string(tulpar::i18n::tr_en(
                    "yontem yalniz struct tipine tanimlanabilir; '",
                    "methods can only be defined on struct types; '")) +
                    *method_of + tulpar::i18n::tr_en("' bir enum", "' is an enum"),
                method_of->c_str(),
                tulpar::i18n::tr_en("enum icin serbest fonksiyon yaz: `func ad(Renk r)`",
                                    "write a free function for an enum: `func name(Color c)`"));
        }
    }

    // Return type (optional, defaults to void).
    // Two forms accepted:
    //   func name(...) { ... }              // no return type
    //   func name(...) int { ... }          // bare type
    //   func name(...): int { ... }         // colon-prefixed (idiomatic)
    DataType return_type = TYPE_UNSPECIFIED;  // yazilmadi != void
    std::optional<std::string> return_custom_type_name;
    std::optional<std::string> return_enum_name;   // K027
    std::string return_generic;
    match(TOKEN_COLON); // consume ':' if present, harmless otherwise
    std::vector<TupleElem> tuple_types;  // bos = coklu donus degil
    if (check(TOKEN_LPAREN)) {
        // COKLU DONUS (P0.1): `func f(): (float, float)` sentezlenmis
        // struct'i doner; govdedeki `return a, b;` ona acilir.
        tuple_types = parse_tuple_type_list();
        return_type = TYPE_CUSTOM;
        return_custom_type_name = tuple_struct_name(tuple_types);
    } else if (!check(TOKEN_LBRACE)) {
        // Same identifier-name snapshot pattern as parameters above —
        // `func make(): Point { ... }` keeps "Point" alive on the AST
        // so the AOT can emit a struct-returning ABI for it.
        if (check(TOKEN_IDENTIFIER)) {
            return_custom_type_name = current().value();
        }
        return_type = parse_type();
        if (last_type_qualified_ && return_type == TYPE_CUSTOM) return_custom_type_name = last_type_custom_name_;  // K013
        if (return_type != TYPE_CUSTOM) return_custom_type_name.reset();
        return_enum_name = last_type_enum_name_;   // K027
        return_generic = last_type_generic_;
    }

    // Fonksiyon govdesi KENDI kapsaminda; parametreler oraya CONST OLMAYAN
    // olarak yaziliyor. Yazilmasaydi, ayni adli bir kuresel `const`
    // parametreyi de kilitlerdi — yani YANLIS POZITIF verirdi
    // (`const int n = 5; func f(int n) { n = 1; }` gecerli olmali).
    struct ScopeGuard {
        Parser* p;
        explicit ScopeGuard(Parser* pp) : p(pp) { p->scope_push(); }
        ~ScopeGuard() { p->scope_pop(); }
    } fn_guard(this);
    for (const auto& prm : parameters) scope_declare(prm.name, false);

    // Function body. Tuple baglami RAII ile: error() firlatiyor ve kurtarma
    // ayni Parser ile suruyor — bayat baglam sonraki fonksiyona sizmasin.
    struct TupleCtxGuard {
        Parser* p;
        std::vector<TupleElem> saved;
        TupleCtxGuard(Parser* pp, std::vector<TupleElem> now)
            : p(pp), saved(std::move(pp->current_tuple_types_)) {
            p->current_tuple_types_ = std::move(now);
        }
        ~TupleCtxGuard() { p->current_tuple_types_ = std::move(saved); }
    } tuple_guard(this, tuple_types);
    struct DepthGuard { int& d; DepthGuard(int& x) : d(x) { d++; } ~DepthGuard() { d--; } } depth_guard(function_depth_);
    auto body = parse_block();

    FunctionDecl decl(name, std::move(parameters), return_type,
                      std::move(body), loc);
    decl.return_custom_type = std::move(return_custom_type_name);
    decl.return_enum_type = std::move(return_enum_name);
    decl.receiver_type = std::move(method_of);
    decl.type_params = type_params;
    decl.return_generic = return_generic;
    return std::make_unique<ASTNode>(std::move(decl));
}

// ---- `@frame` (K038, 2026-09-28) --------------------------------------------
//
// Oyun dongusunun her karesinde cagrilan fonksiyon gecici dizgi/dizi/nesne
// uretiyor; motor bunu elle yapiyordu (tulpar-engine tulpar/engine.tpr:
// `_kb_cp = arena_save(); ... arena_drop(_kb_cp)`). Elle yazim iki yerde
// kolayca delinir: erken `return` drop'u atlar, `throw` da — ikisinde de
// 32'lik kontrol noktasi yigini sizar ve 32 kareden sonra arena_save -1
// doner (geri sarma durur, bellek birikir). `@frame` ayristiricida SEKER:
//
//   var __fcp = __frame_arena_save();   // = arena_save, ama dolu yiginda -1
//   if (__fcp < 0) { throw "@frame 'f': ... yigini dolu"; }   // sessiz degil
// (Kullanicinin arena_save'i 2026-11-26'dan beri dolu yiginda kendisi atiyor;
// seker ic adi kullaniyor ki hata mesaji fonksiyonun adini tasisin.)
//   try { <govde: her `return e;` -> { T __fr = persist(e);
//                                      arena_drop(__fcp); return __fr; }> }
//   catch (__fe) { var __fe2 = persist(__fe); arena_drop(__fcp); throw __fe2; }
//   arena_drop(__fcp);
//
// Donus degeri ve istisna `persist` ile kalici bellege kopyalanir — yoksa
// drop onlari serbest birakip SARKAN deger dondururdu. Global'e yazilan deger
// zaten yazma bariyeriyle kalici (#347). Lambda/ic fonksiyon govdesine
// inilmez: onlarin `return`u kendi fonksiyonlarinindir.
namespace {

std::unique_ptr<ASTNode> frame_call(const char *fn, std::unique_ptr<ASTNode> arg,
                                    SourceLocation L) {
    std::vector<std::unique_ptr<ASTNode>> args;
    if (arg) args.push_back(std::move(arg));
    return std::make_unique<ASTNode>(FunctionCall(fn, std::move(args), L));
}

std::unique_ptr<ASTNode> frame_ident(const char *n, SourceLocation L) {
    return std::make_unique<ASTNode>(Identifier(n, L));
}

void frame_rewrite_returns(std::unique_ptr<ASTNode> &node, DataType rt,
                           const std::optional<std::string> &rcustom) {
    if (!node) return;
    auto &v = node->value;
    if (auto *ret = std::get_if<ReturnStatement>(&v)) {
        SourceLocation L = ret->loc;
        std::vector<std::unique_ptr<ASTNode>> st;
        if (ret->value) {
            DataType dt = (rt == TYPE_VOID || rt == TYPE_UNSPECIFIED) ? TYPE_UNKNOWN : rt;
            VariableDecl vd("__fr", dt, frame_call("persist", std::move(ret->value), L), L);
            if (dt == TYPE_CUSTOM) vd.custom_type = rcustom;
            st.push_back(std::make_unique<ASTNode>(std::move(vd)));
            st.push_back(frame_call("arena_drop", frame_ident("__fcp", L), L));
            st.push_back(std::make_unique<ASTNode>(ReturnStatement(frame_ident("__fr", L), L)));
        } else {
            st.push_back(frame_call("arena_drop", frame_ident("__fcp", L), L));
            st.push_back(std::make_unique<ASTNode>(ReturnStatement(nullptr, L)));
        }
        node = std::make_unique<ASTNode>(Block(std::move(st), L));
        return;
    }
    if (auto *b = std::get_if<Block>(&v)) {
        for (auto &s : b->statements) frame_rewrite_returns(s, rt, rcustom);
    } else if (auto *i = std::get_if<IfStatement>(&v)) {
        frame_rewrite_returns(i->then_branch, rt, rcustom);
        frame_rewrite_returns(i->else_branch, rt, rcustom);
    } else if (auto *w = std::get_if<WhileLoop>(&v)) {
        frame_rewrite_returns(w->body, rt, rcustom);
    } else if (auto *f = std::get_if<ForLoop>(&v)) {
        frame_rewrite_returns(f->body, rt, rcustom);
    } else if (auto *fi = std::get_if<ForInLoop>(&v)) {
        frame_rewrite_returns(fi->body, rt, rcustom);
    } else if (auto *tc = std::get_if<TryCatch>(&v)) {
        frame_rewrite_returns(tc->try_block, rt, rcustom);
        frame_rewrite_returns(tc->catch_block, rt, rcustom);
        frame_rewrite_returns(tc->finally_block, rt, rcustom);
    } else if (auto *m = std::get_if<MatchExpr>(&v)) {
        for (auto &arm : m->arms) frame_rewrite_returns(arm.body, rt, rcustom);
    }
    // LambdaExpr / FunctionDecl: BILEREK inilmiyor (kendi return'leri).
}

void frame_desugar(FunctionDecl &fd) {
    SourceLocation L = fd.loc;
    frame_rewrite_returns(fd.body, fd.return_type, fd.return_custom_type);
    std::vector<std::unique_ptr<ASTNode>> st;
    st.push_back(std::make_unique<ASTNode>(
        VariableDecl("__fcp", TYPE_UNKNOWN, frame_call("__frame_arena_save", nullptr, L), L)));
    {
        std::vector<std::unique_ptr<ASTNode>> thr;
        std::string msg = "@frame '" + fd.name +
                          "': arena kontrol noktasi yigini dolu (32) — ic ice/ozyinelemeli "
                          "@frame ya da dengesiz arena_save / frame checkpoint stack full";
        thr.push_back(std::make_unique<ASTNode>(
            ThrowStatement(std::make_unique<ASTNode>(StringLiteral(msg, L)), L)));
        st.push_back(std::make_unique<ASTNode>(IfStatement(
            std::make_unique<ASTNode>(BinaryOp(frame_ident("__fcp", L),
                                               std::make_unique<ASTNode>(IntLiteral(0, L)),
                                               TOKEN_LESS, L)),
            std::make_unique<ASTNode>(Block(std::move(thr), L)), nullptr, L)));
    }
    {
        std::vector<std::unique_ptr<ASTNode>> cb;
        cb.push_back(std::make_unique<ASTNode>(VariableDecl(
            "__fe2", TYPE_UNKNOWN, frame_call("persist", frame_ident("__fe", L), L), L)));
        cb.push_back(frame_call("arena_drop", frame_ident("__fcp", L), L));
        cb.push_back(std::make_unique<ASTNode>(ThrowStatement(frame_ident("__fe2", L), L)));
        st.push_back(std::make_unique<ASTNode>(TryCatch(
            std::move(fd.body), "__fe", std::make_unique<ASTNode>(Block(std::move(cb), L)),
            nullptr, L)));
    }
    st.push_back(frame_call("arena_drop", frame_ident("__fcp", L), L));
    fd.body = std::make_unique<ASTNode>(Block(std::move(st), L));
}

}  // namespace

std::unique_ptr<ASTNode> Parser::parse_attributed_function() {
    const int at_line = current().line();
    bool frame = false, no_alloc = false, thread_local_attr = false, repr_c = false;
    while (match(TOKEN_AT)) {
        Token a = expect(TOKEN_IDENTIFIER, "Expected attribute name after '@'");
        if (a.value() == "frame") {
            frame = true;
        } else if (a.value() == "no_alloc") {
            no_alloc = true;
        } else if (a.value() == "thread_local") {
            thread_local_attr = true;
        } else if (a.value() == "repr") {
            // `@repr(C)` (K036). Yalniz C: std140/std430 GLSL'e ozgu (vec3
            // hizalamasi) ve dilde vektor tipi yok — sessizce C'ye dusmesin.
            expect(TOKEN_LPAREN, "Expected '(' after @repr");
            Token r = expect(TOKEN_IDENTIFIER, "Expected layout name in @repr(...)");
            expect(TOKEN_RPAREN, "Expected ')' after @repr(...)");
            if (r.value() != "C") {
                error(std::string(tulpar::i18n::tr_en("desteklenmeyen yerlesim '@repr(",
                                                      "unsupported layout '@repr(")) +
                      r.value() +
                      tulpar::i18n::tr_en(")' (yalniz @repr(C))", ")' (only @repr(C))") +
                      " at line " + std::to_string(r.line()));
            }
            repr_c = true;
        } else {
            error(std::string(tulpar::i18n::tr_en("bilinmeyen nitelik '@",
                                                  "unknown attribute '@")) +
                  a.value() +
                  tulpar::i18n::tr_en("' (bilinenler: @frame, @no_alloc, @thread_local, @repr(C))",
                                      "' (known: @frame, @no_alloc, @thread_local, @repr(C))") +
                  " at line " + std::to_string(a.line()));
        }
    }
    // `@repr(C) type T { ... }` (K036): struct'a C yerlesimi sozu. Fonksiyon /
    // degisken nitelikleriyle karismaz.
    if (repr_c) {
        if (frame || no_alloc || thread_local_attr || !check(TOKEN_TYPE_KW)) {
            error(std::string(tulpar::i18n::tr_en(
                      "@repr(C) yalniz bir struct (type) bildirimine uygulanir",
                      "@repr(C) applies only to a struct (type) declaration")) +
                  " at line " + std::to_string(at_line));
        }
        return parse_type_decl(true);
    }
    // `@thread_local int x = 0;` (K040): ust duzey global'in thread basina
    // kopyasi. Fonksiyon nitelikleriyle karismaz.
    if (thread_local_attr) {
        if (frame || no_alloc || check(TOKEN_FUNC) || check(TOKEN_ASYNC)) {
            error(std::string(tulpar::i18n::tr_en(
                      "@thread_local yalniz bir global degisken bildirimine uygulanir",
                      "@thread_local applies only to a global variable declaration")) +
                  " at line " + std::to_string(at_line));
        }
        const bool top = decl_scopes_.size() <= 1;
        auto vd_node = parse_variable_decl();
        auto *vd = vd_node ? std::get_if<VariableDecl>(&vd_node->value) : nullptr;
        if (!vd) return vd_node;
        if (!top) {
            report_soft_parse_error(
                vd->loc.line,
                tulpar::i18n::tr_en("@thread_local yalniz UST DUZEY global'de anlamli (yerel "
                                    "degisken zaten thread'e ozel)",
                                    "@thread_local is only meaningful on a TOP-LEVEL global (a "
                                    "local is already per-thread)"),
                "@thread_local", nullptr);
        } else if (vd->data_type != TYPE_INT && vd->data_type != TYPE_FLOAT &&
                   vd->data_type != TYPE_BOOL) {
            report_soft_parse_error(
                vd->loc.line,
                tulpar::i18n::tr_en("@thread_local simdilik yalniz int/float/bool global "
                                    "(nesne tutan thread'e ozel global arena/bariyer "
                                    "anlamini degistirirdi)",
                                    "@thread_local currently supports only int/float/bool "
                                    "globals"),
                "@thread_local", nullptr);
        }
        vd->is_thread_local = true;
        return vd_node;
    }
    const bool is_async = match(TOKEN_ASYNC);
    if (!check(TOKEN_FUNC)) {
        error(std::string(tulpar::i18n::tr_en(
                  "nitelik (@...) yalniz bir fonksiyon tanimindan once gelebilir",
                  "an attribute (@...) may only precede a function declaration")) +
              " at line " + std::to_string(at_line));
    }
    auto fn = parse_function_decl();
    if (!fn || !std::holds_alternative<FunctionDecl>(fn->value)) return fn;
    FunctionDecl &fd = std::get<FunctionDecl>(fn->value);
    fd.is_async = is_async;
    fd.no_alloc = no_alloc;
    if (frame && no_alloc) {
        // Celisik degil ama anlamsiz: @frame ayirmayi geri sarar, @no_alloc
        // ayirmayi yasaklar; seker acilimi (try/catch, persist) da @no_alloc
        // denetimini kendi urettigi kodla kirmizi yapardi.
        report_soft_parse_error(
            fd.loc.line,
            tulpar::i18n::tr_en("@frame ve @no_alloc birlikte kullanilamaz (biri ayirmayi "
                                "geri sarar, digeri yasaklar)",
                                "@frame and @no_alloc cannot be combined (one reclaims "
                                "allocations, the other forbids them)"),
            "@frame", nullptr);
        return fn;
    }
    if (frame) {
        const bool tuple_ret = fd.return_custom_type &&
                               fd.return_custom_type->rfind("__tup_", 0) == 0;
        if (is_async) {
            report_soft_parse_error(
                fd.loc.line,
                tulpar::i18n::tr_en("@frame async fonksiyonda desteklenmiyor (coroutine "
                                    "kareyi asar)",
                                    "@frame is not supported on an async function (the "
                                    "coroutine outlives the frame)"),
                "@frame", nullptr);
        } else if (tuple_ret) {
            report_soft_parse_error(
                fd.loc.line,
                tulpar::i18n::tr_en("@frame coklu donuslu (tuple) fonksiyonda henuz "
                                    "desteklenmiyor",
                                    "@frame is not yet supported on a tuple-returning "
                                    "function"),
                "@frame", nullptr);
        } else {
            frame_desugar(fd);
        }
        fd.is_frame = true;
    }
    return fn;
}

std::unique_ptr<ASTNode> Parser::parse_type_decl(bool repr_c) {
    SourceLocation loc(current().line(), current().column());
    advance(); // consume 'type'

    Token name_tok = expect(TOKEN_IDENTIFIER, "Expected type name");
    std::string name = name_tok.value();

    TypeDecl type_decl(name, loc);
    type_decl.repr_c = repr_c;

    // `struct Kutu<T> { T deger; }` — jenerik struct (tip silinir: T alani tipsiz).
    struct GenericScopeGuard {
        std::vector<std::vector<std::string>>& st;
        bool on = false;
        ~GenericScopeGuard() { if (on) st.pop_back(); }
    } generic_guard{generic_scopes_};
    if (check(TOKEN_LESS)) {
        type_decl.type_params = parse_type_params();
        generic_scopes_.push_back(type_decl.type_params);
        generic_guard.on = true;
        if (repr_c)
            error("'" + name + "': @repr(C) struct jenerik olamaz / a @repr(C) struct cannot be generic");
    }
    
    expect(TOKEN_LBRACE, "Expected '{' after type name");
    
    bool has_small = false;   // f32 / i32 alan var mi
    while (!check(TOKEN_RBRACE) && !is_at_end()) {
        // `f32` / `i32` (K037/K035): BAGLAMSAL tip adi — anahtar sozcuk
        // degil; `float f32 = ...` gibi bir degisken adi gecerli kalir
        // (tests/float_precision.test.tpr). Yalniz struct alaninda ve ardindan
        // alan adi gelirken. Ayni adli bir kullanici tipi (`type f32 {..}`)
        // varsa o kazanir. Degerin dildeki tipi float/int; depolama 4 bayt.
        unsigned char bits = 0;
        DataType field_type;
        std::optional<std::string> field_custom;   // `P ic;` -> "P"
        if (check(TOKEN_IDENTIFIER) &&
            (current().value() == "f32" || current().value() == "i32") &&
            peek(1).type() == TOKEN_IDENTIFIER && !user_type_declared(current().value())) {
            field_type = current().value() == "f32" ? TYPE_FLOAT : TYPE_INT;
            bits = 32;
            has_small = true;
            advance();
        } else {
            if (check(TOKEN_IDENTIFIER)) field_custom = current().value();
            field_type = parse_type();
            if (field_type != TYPE_CUSTOM) field_custom.reset();
        }
        Token field_name = expect(TOKEN_IDENTIFIER, "Expected field name");

        // Ayni struct'ta ayni alan adi IKI KEZ (K062, 2026-09-27): eskiden
        // sessizce kabul ediliyordu — `struct C { int x; float x; }` icin
        // `c.x = 3.5; print(c.x)` "3" basiyordu (yazma bir yuvaya, okuma
        // ad aramasiyla ilkine). enum'daki yinelenen uye hatasiyla ayni sinif.
        for (const auto& fn : type_decl.field_names) {
            if (fn == field_name.value()) {
                error("'" + name + "' struct'inda '" + fn + "' alani yinelendi / duplicate "
                      "field '" + fn + "' in struct '" + name + "' at line " +
                      std::to_string(field_name.line()));
            }
        }

        {
            int gi = -1;
            const std::string& g = last_type_generic_;
            for (size_t k = 0; k < type_decl.type_params.size() && bits == 0; k++)
                if (g == type_decl.type_params[k]) gi = (int)k;
            type_decl.field_generic.push_back(gi);
        }
        type_decl.field_types.push_back(field_type);
        type_decl.field_names.push_back(field_name.value());
        type_decl.field_custom_types.push_back(std::move(field_custom));
        type_decl.field_defaults.push_back(nullptr);
        type_decl.field_bits.push_back(bits);

        expect(TOKEN_SEMICOLON, "Expected ';' after field");
    }

    expect(TOKEN_RBRACE, "Expected '}' after type body");

    // 4 baytlik depolama yalniz KUTUSUZ struct'ta var (butun alanlar
    // int/float/bool). str/dizi/json/ic ice struct alanli bir struct kutulu
    // nesne olarak yasar; orada `f32` sessizce 8 baytlik float olurdu.
    // `@repr(C)` (K036) ayni kural: C'de temsil edilemeyen alan (str, dizi,
    // json, ic ice struct) yerlesim sozunu bozar.
    if (has_small || repr_c) {
        for (size_t i = 0; i < type_decl.field_types.size(); i++) {
            const DataType ft = type_decl.field_types[i];
            if (ft != TYPE_INT && ft != TYPE_FLOAT && ft != TYPE_BOOL) {
                if (repr_c)
                    error("'" + name + "': @repr(C) struct yalniz int/float/bool/f32/i32 alan "
                          "tasiyabilir ('" + type_decl.field_names[i] + "' degil) / a @repr(C) "
                          "struct may only hold scalar fields ('" + type_decl.field_names[i] +
                          "' is not) at line " + std::to_string(loc.line));
                else
                    error("'" + name + "': f32/i32 alanli struct yalniz int/float/bool/f32/i32 "
                          "alan tasiyabilir ('" + type_decl.field_names[i] + "' degil) / a struct "
                          "with f32/i32 fields may only hold scalar fields ('" +
                          type_decl.field_names[i] + "' is not) at line " + std::to_string(loc.line));
                break;
            }
        }
        // C'deki `bool` 1 bayt (_Bool); varsayilan yerlesimde bool i64 yuva.
        if (repr_c)
            for (size_t i = 0; i < type_decl.field_types.size(); i++)
                if (type_decl.field_types[i] == TYPE_BOOL) type_decl.field_bits[i] = 8;
    }

    return std::make_unique<ASTNode>(std::move(type_decl));
}

// ---- `enum` (P0.2, 2026-09-21) ---------------------------------------------
// Bkz. parser.hpp'deki enum notu: enum bir AYRISTIRICI sekeridir.

// Tamsayi sabiti tokeninin degeri — parse_primary ile AYNI kural (stoll,
// tasmada INT64_MAX'a kirpma). Lexer `0xFF`/`0b1010`/`1_000` bicimlerini
// zaten ondalik metne cevirdigi icin burada ayri bir taban isi yok.
static long long enum_int_literal(const std::string& tok) {
    try {
        return std::stoll(tok);
    } catch (const std::out_of_range&) {
        return INT64_MAX;
    } catch (const std::invalid_argument&) {
        return 0;
    }
}

// Yuk tipinin metni; bazi tokenlerin degeri bos olabilir. Temel tiplerin
// Turkce/Ingilizce yazimi ayni yuvayi paylassin diye tek ada iner.
static std::string enum_token_text(const Token& t) {
    switch (t.type()) {
        case TOKEN_INT_TYPE: return "int";
        case TOKEN_FLOAT_TYPE: return "float";
        case TOKEN_STR_TYPE: return "str";
        case TOKEN_BOOL_TYPE: return "bool";
        case TOKEN_JSON_TYPE: return "json";
        case TOKEN_ARRAY_TYPE: return "array";
        case TOKEN_VAR: return "var";
        case TOKEN_ARRAY_INT: return "arrayInt";
        case TOKEN_ARRAY_FLOAT: return "arrayFloat";
        case TOKEN_ARRAY_STR: return "arrayStr";
        case TOKEN_ARRAY_BOOL: return "arrayBool";
        case TOKEN_ARRAY_JSON: return "arrayJson";
        case TOKEN_LBRACKET: return "[";
        case TOKEN_RBRACKET: return "]";
        case TOKEN_LESS: return "<";
        case TOKEN_GREATER: return ">";
        case TOKEN_COMMA: return ",";
        case TOKEN_DOT: return ".";
        default: return t.value().empty() ? std::string("?") : t.value();
    }
}

// Token dizisindeki ust duzey `enum AD { ... }` kaliplarini topla (hata
// vermez). `decl_base` yerel dosyada 0 (decl_token = token indeksi); import
// edilen modulde SIZE_MAX (hicbir yerel bildirimle eslesmez).
template <typename Info>
static void collect_enums(const std::vector<Token>& toks,
                          std::vector<std::pair<std::string, Info>>& out,
                          bool imported) {
    const size_t n = toks.size();
    for (size_t i = 0; i + 2 < n; i++) {
        if (toks[i].type() != TOKEN_ENUM) continue;
        if (toks[i + 1].type() != TOKEN_IDENTIFIER ||
            toks[i + 2].type() != TOKEN_LBRACE) continue;
        Info info;
        info.decl_token = imported ? SIZE_MAX : i;
        long long next = 0;
        size_t j = i + 3;
        while (j < n && toks[j].type() == TOKEN_IDENTIFIER) {
            const std::string member = toks[j].value();
            long long val = next;
            j++;
            // `Daire(float r, Dusman[] ds)` — yuk listesi. Alan = virgule
            // kadar tokenler; sonuncusu ad, oncesi tip metni. Bozuk bicimde
            // erken biter; parse_data_enum_body raporlar.
            info.payloads.emplace_back();
            if (j < n && toks[j].type() == TOKEN_LPAREN) {
                info.carries = true;
                std::unordered_map<std::string, int> used;
                int depth = 0;
                std::string type_text, last;
                auto flush = [&]() {
                    if (last.empty()) return;
                    const std::string slot =
                        "$" + type_text + std::to_string(used[type_text]++);
                    info.payloads.back().push_back({type_text, last, slot});
                    type_text.clear();
                    last.clear();
                };
                for (j++; j < n; j++) {
                    const TulparTokenType t = toks[j].type();
                    if (t == TOKEN_RPAREN || t == TOKEN_LBRACE || t == TOKEN_RBRACE ||
                        t == TOKEN_SEMICOLON || t == TOKEN_EOF) break;
                    if (t == TOKEN_LESS) depth++;
                    if (t == TOKEN_GREATER) depth--;
                    if (t == TOKEN_COMMA && depth == 0) { flush(); continue; }
                    type_text += last;
                    last = enum_token_text(toks[j]);
                }
                flush();
                if (j < n && toks[j].type() == TOKEN_RPAREN) j++;
            }
            if (j < n && toks[j].type() == TOKEN_ASSIGN) {
                j++;
                bool neg = false;
                if (j < n && toks[j].type() == TOKEN_MINUS) { neg = true; j++; }
                if (j < n && toks[j].type() == TOKEN_INT_LITERAL) {
                    val = enum_int_literal(toks[j].value());
                    if (neg) val = -val;
                    j++;
                } else {
                    break;  // hatali deger; parse_enum_decl raporlar
                }
            }
            info.members.emplace_back(member, val);
            next = val + 1;
            if (j < n && toks[j].type() == TOKEN_COMMA) j++;
        }
        out.emplace_back(toks[i + 1].value(), std::move(info));
    }
}

bool Parser::is_import_alias(const std::string& name) const {
    for (const auto& a : import_aliases_)
        if (a == name) return true;
    return false;
}

bool Parser::user_type_declared(const std::string& name) const {
    for (size_t i = 0; i + 1 < tokens_.size(); i++) {
        if (tokens_[i].type() == TOKEN_TYPE_KW && tokens_[i + 1].type() == TOKEN_IDENTIFIER &&
            tokens_[i + 1].value() == name)
            return true;
    }
    return false;
}

bool Parser::qualified_type_at(int offset) const {
    const Token& a = peek(offset);
    return a.type() == TOKEN_IDENTIFIER && is_import_alias(a.value()) &&
           peek(offset + 1).type() == TOKEN_DOT && peek(offset + 2).type() == TOKEN_IDENTIFIER;
}

void Parser::prescan_enums() {
    // K013: `import "..." as <ad>` takma adlari — `ad.Tip` nitelikli tip adi.
    for (size_t i = 0; i + 3 < tokens_.size(); i++) {
        if (tokens_[i].type() == TOKEN_IMPORT && tokens_[i + 1].type() == TOKEN_STRING_LITERAL &&
            tokens_[i + 2].type() == TOKEN_IDENTIFIER && tokens_[i + 2].value() == "as" &&
            tokens_[i + 3].type() == TOKEN_IDENTIFIER)
            import_aliases_.push_back(tokens_[i + 3].value());
    }
    std::vector<std::pair<std::string, EnumInfo>> found;
    collect_enums(tokens_, found, false);
    for (auto& e : found) {
        // Ilk bildirim kazanir; ikincisini parse_enum_decl "yeniden
        // tanimlandi" diye reddeder (decl_token karsilastirmasi).
        if (enums_.count(e.first)) continue;
        enums_[e.first] = std::move(e.second);
    }
    prescan_imported_enums();
}

// ---- import edilen modulun enum'lari (K028) -------------------------------
namespace {
TulparImportLoader g_import_loader = nullptr;
std::string g_import_dir;

// Modul basina bir kez sozcuklenir: AOT her modulu ayri ayristiriyor ve her
// ayristirma kendi import'larini yeniden tarar; kaynak ayniysa (ozet) sonuc
// yeniden kullanilir. Anahtar dizin + ad — LSP'de dosya degisince ozet tutmaz
// ve yeniden sozcuklenir.
struct ImportedEnumScan {
    bool filled = false;
    size_t src_hash = 0;
    std::vector<std::pair<std::string, Parser::EnumInfo>> enums;
    std::vector<Parser::RawTupleSig> tuple_sigs;   // K030
    std::vector<std::string> imports;
    std::string dir;
};
std::unordered_map<std::string, ImportedEnumScan>& import_scan_cache() {
    static std::unordered_map<std::string, ImportedEnumScan> c;
    return c;
}

// Token dizisindeki `import "<ad>"` adlari (ust duzey olmasi gerekmez:
// AOT da yalniz ust duzeyi isliyor ama yanlis pozitif burada zararsiz —
// bulunamayan modul sessizce atlanir).
std::vector<std::string> collect_imports(const std::vector<Token>& toks) {
    std::vector<std::string> out;
    for (size_t i = 0; i + 1 < toks.size(); i++) {
        if (toks[i].type() == TOKEN_IMPORT && toks[i + 1].type() == TOKEN_STRING_LITERAL)
            out.push_back(toks[i + 1].value());
    }
    return out;
}

// Ayni tarama, `import "m" as a` takma adiyla (yoksa bos). Yalniz ana
// dosyanin KOK import'lari icin: takma ad yalniz o modulun kendi ust duzey
// fonksiyonlarini `a__ad`a cevirir (import_alias.cpp), ic ice modulleri degil.
std::vector<std::pair<std::string, std::string>> collect_imports_alias(
        const std::vector<Token>& toks) {
    std::vector<std::pair<std::string, std::string>> out;
    for (size_t i = 0; i + 1 < toks.size(); i++) {
        if (toks[i].type() != TOKEN_IMPORT || toks[i + 1].type() != TOKEN_STRING_LITERAL)
            continue;
        std::string alias;
        if (i + 3 < toks.size() && toks[i + 2].type() == TOKEN_IDENTIFIER &&
            toks[i + 2].value() == "as" && toks[i + 3].type() == TOKEN_IDENTIFIER)
            alias = toks[i + 3].value();
        out.emplace_back(toks[i + 1].value(), alias);
    }
    return out;
}
}  // namespace

void tulpar_parser_set_import_loader(TulparImportLoader fn) { g_import_loader = fn; }
void tulpar_parser_set_import_dir(const std::string& dir) { g_import_dir = dir; }
std::string tulpar_parser_get_import_dir() { return g_import_dir; }

void Parser::prescan_imported_enums() {
    if (!g_import_loader) return;
    std::vector<std::pair<std::string, std::string>> roots = collect_imports_alias(tokens_);
    if (roots.empty()) return;
    // (ad, ice aktaranin dizini, derinlik, takma ad) — AOT'nin cozum sirasi gibi.
    struct Item { std::string name, from_dir; int depth; std::string alias; };
    std::vector<Item> work;
    for (auto it = roots.rbegin(); it != roots.rend(); ++it)
        work.push_back({it->first, g_import_dir, 0, it->second});
    std::unordered_map<std::string, bool> visited;
    while (!work.empty()) {
        Item cur = work.back();
        work.pop_back();
        if (cur.depth > 8) continue;
        std::string src, dir;
        if (!g_import_loader(cur.name, cur.from_dir, src, dir)) continue;
        const std::string key = dir + '\x1f' + cur.name;
        // Takma adli ve adsiz ayni modul ayri anahtarlar (imzalar farkli adla girer).
        if (visited.count(key + '\x1f' + cur.alias)) continue;
        visited[key + '\x1f' + cur.alias] = true;
        ImportedEnumScan& scan = import_scan_cache()[key];
        const size_t h = std::hash<std::string>{}(src);
        if (!scan.filled || scan.src_hash != h) {
            scan = ImportedEnumScan{};
            scan.filled = true;
            scan.src_hash = h;
            scan.dir = dir;
            // Ucuz on eleme: ne `enum`, ne `import`, ne tuple donusu (`: (`)
            // geciyorsa sozcukleme yok.
            if (src.find("enum") != std::string::npos || src.find("import") != std::string::npos ||
                src.find(": (") != std::string::npos || src.find(":(") != std::string::npos) {
                std::vector<Token> toks;
                // On tarama SESSIZ: modulun sozcukleyici hatasi, modul
                // asil ayristirildiginda kendi adiyla basilir (oyun geri
                // bildirimi #4) — burada basmak ikinci, dosya adsiz kopyaydi.
                const bool onceki_sessiz = tulpar::diag_quiet();
                tulpar::diag_set_quiet(true);
                try {
                    Lexer lx(src);
                    while (true) {
                        Token t = lx.next_token();
                        const bool eof = t.type() == TOKEN_EOF;
                        toks.push_back(std::move(t));
                        if (eof) break;
                    }
                } catch (...) {
                    toks.clear();
                }
                tulpar::diag_set_quiet(onceki_sessiz);
                collect_enums(toks, scan.enums, true);
                scan.tuple_sigs = scan_tuple_sigs_raw(toks);
                scan.imports = collect_imports(toks);
            }
        }
        for (const auto& e : scan.enums) {
            if (enums_.count(e.first)) continue;  // yerel / ilk gelen kazanir
            EnumInfo info;
            info = e.second;
            info.decl_token = SIZE_MAX;
            enums_[e.first] = std::move(info);
        }
        for (const auto& sig : scan.tuple_sigs)
            imported_tuple_sigs_raw_.emplace_back(
                cur.alias.empty() ? sig.first : cur.alias + "__" + sig.first, sig.second);
        for (auto it = scan.imports.rbegin(); it != scan.imports.rend(); ++it)
            work.push_back({*it, scan.dir, cur.depth + 1, std::string()});
    }
}

bool Parser::is_enum_name(const std::string& name) const {
    auto it = enums_.find(name);
    return it != enums_.end() && !it->second.carries;
}

// ---- VERI TASIYAN ENUM (2026-12-28) — bkz. parser.hpp EnumPayload ----------
const Parser::EnumInfo* Parser::data_enum(const std::string& name) const {
    auto it = enums_.find(name);
    return it != enums_.end() && it->second.carries ? &it->second : nullptr;
}

std::string Parser::enum_tag_field(const std::string& name, const EnumInfo& info) {
    std::string out = "$" + name;
    for (size_t i = 0; i < info.members.size(); i++) {
        out += ";" + info.members[i].first;
        if (i < info.payloads.size())
            for (const auto& p : info.payloads[i]) out += " " + p.name + " " + p.slot;
    }
    return out;
}

// `Daire(float r)` — hata metinlerinde uyenin bildirimdeki yazimi.
static std::string enum_variant_text(const std::string& enum_name, const std::string& member,
                                     const std::vector<Parser::EnumPayload>& payload) {
    std::string out = enum_name + "." + member;
    if (payload.empty()) return out;
    out += "(";
    for (size_t i = 0; i < payload.size(); i++)
        out += (i ? ", " : "") + payload[i].type_text + " " + payload[i].name;
    return out + ")";
}

static size_t enum_member_index(const Parser::EnumInfo& info, const std::string& member) {
    size_t i = 0;
    while (i < info.members.size() && info.members[i].first != member) i++;
    return i;
}

// `{` tuketildi. Uretilenler: EnumDecl (LSP/doc) + TypeDecl + kol basina bir
// kurucu fonksiyon; son ikisi pending_after_ ile ayni duzeye eklenir.
// Kurucu, parametre tiplerini aynen tasidigi icin sayi/tip denetimi olagan
// cagri denetimidir. Skaler olmayan yuk `json` yuvada durur: kendini iceren
// enum (`Topla(Ifade sol, Ifade sag)`) boyle mumkun.
std::unique_ptr<ASTNode> Parser::parse_data_enum_body(const std::string& name, SourceLocation loc,
                                                      size_t decl_tok) {
    using tulpar::i18n::tr_en;
    const EnumInfo info = *data_enum(name);
    if (user_type_declared(name))
        error("'" + name + "'" + tr_en(" hem struct hem enum olarak tanimlandi",
                                       " is defined both as a struct and as an enum"));
    const std::string tag = enum_tag_field(name, info);
    EnumDecl decl(name, loc);
    TypeDecl td(name, loc);
    auto add_field = [&](const std::string& fname, DataType t) {
        td.field_names.push_back(fname);
        td.field_types.push_back(t);
        td.field_custom_types.push_back(std::nullopt);
        td.field_defaults.push_back(nullptr);
    };
    add_field(tag, TYPE_INT);
    std::vector<std::unique_ptr<ASTNode>> ctors;

    while (!check(TOKEN_RBRACE) && !is_at_end()) {
        Token member = expect(TOKEN_IDENTIFIER,
                              "enum uyesi adi bekleniyordu / Expected enum member name");
        const SourceLocation mloc(member.line(), member.column());
        for (const auto& m : decl.members)
            if (m.first == member.value())
                error("'" + name + "' sayiminda '" + member.value() +
                      "' uyesi yinelendi / duplicate enum member '" + member.value() + "' in '" +
                      name + "'");
        const size_t idx = decl.members.size();
        std::vector<Parameter> params;
        if (match(TOKEN_LPAREN)) {
            if (check(TOKEN_RPAREN))
                error("'" + member.value() + "'" +
                      tr_en(": bos yuk listesi; veri tasimayan uyeyi parantezsiz yaz",
                            ": empty payload; write a member without data without parentheses"));
            do {
                std::optional<std::string> custom;
                if (check(TOKEN_IDENTIFIER)) custom = current().value();
                const DataType t = parse_type();
                if (last_type_qualified_ && t == TYPE_CUSTOM) custom = last_type_custom_name_;
                if (t != TYPE_CUSTOM) custom.reset();
                if (!check(TOKEN_IDENTIFIER))
                    error("'" + member.value() + "'" +
                          tr_en(": her yuk alani ad ister, or. `Daire(float r)`",
                                ": every payload field needs a name, e.g. `Circle(float r)`"));
                Parameter par(current().value(), t);
                advance();
                par.custom_type = std::move(custom);
                par.enum_type = last_type_enum_name_;
                par.row_type = last_type_row_;
                par.elem_custom_type = is_array_type(t) ? last_type_custom_name_ : std::nullopt;
                for (const auto& q : params)
                    if (q.name == par.name)
                        error("'" + member.value() + "': '" + par.name + "'" +
                              tr_en(" alani yinelendi", " is declared twice"));
                params.push_back(std::move(par));
            } while (match(TOKEN_COMMA));
            expect(TOKEN_RPAREN, "Expected ')' after enum payload");
        }
        if (check(TOKEN_ASSIGN))
            error("'" + name + "'" +
                  tr_en(" veri tasiyan bir enum; uyelerine sayi atanamaz",
                        " carries data; its members cannot be given numbers"));
        if (idx >= info.payloads.size() || info.payloads[idx].size() != params.size())
            error(tr_en("enum yuku anlasilamadi", "could not understand the enum payload"));

        // func Sekil.Daire(float r): Sekil { Sekil $e = {tag: 0, $float0: r}; return $e; }
        std::vector<std::pair<std::string, std::unique_ptr<ASTNode>>> fields;
        fields.emplace_back(tag, std::make_unique<ASTNode>(IntLiteral((long long)idx, mloc)));
        for (size_t i = 0; i < params.size(); i++) {
            const std::string& slot = info.payloads[idx][i].slot;
            const DataType t = params[i].type;
            const bool scalar =
                t == TYPE_INT || t == TYPE_FLOAT || t == TYPE_BOOL || t == TYPE_STRING;
            if (std::find(td.field_names.begin(), td.field_names.end(), slot) ==
                td.field_names.end())
                add_field(slot, scalar ? t : TYPE_JSON);
            fields.emplace_back(slot, std::make_unique<ASTNode>(Identifier(params[i].name, mloc)));
        }
        VariableDecl vd("$e", TYPE_CUSTOM,
                        std::make_unique<ASTNode>(ObjectLiteral(std::move(fields), mloc)), mloc);
        vd.custom_type = name;
        std::vector<std::unique_ptr<ASTNode>> body;
        body.push_back(std::make_unique<ASTNode>(std::move(vd)));
        body.push_back(std::make_unique<ASTNode>(
            ReturnStatement(std::make_unique<ASTNode>(Identifier("$e", mloc)), mloc)));
        FunctionDecl fn(name + "." + member.value(), std::move(params), TYPE_CUSTOM,
                        std::make_unique<ASTNode>(Block(std::move(body), mloc)), mloc);
        fn.return_custom_type = name;
        ctors.push_back(std::make_unique<ASTNode>(std::move(fn)));

        decl.members.emplace_back(member.value(), (long long)idx);
        if (!match(TOKEN_COMMA)) break;
    }
    expect(TOKEN_RBRACE, "enum govdesinden sonra '}' bekleniyordu / Expected '}' after enum body");
    match(TOKEN_SEMICOLON);
    enums_[name].decl_token = decl_tok;
    pending_after_.push_back(std::make_unique<ASTNode>(std::move(td)));
    for (auto& c : ctors) pending_after_.push_back(std::move(c));
    return std::make_unique<ASTNode>(std::move(decl));
}

// `Sekil.Daire` okundu, imlec sonrasinda.
std::unique_ptr<ASTNode> Parser::parse_enum_constructor(const std::string& name,
                                                        const EnumInfo& info, const Token& member,
                                                        SourceLocation loc) {
    using tulpar::i18n::tr_en;
    const size_t idx = enum_member_index(info, member.value());
    if (idx >= info.members.size())
        error("'" + name + "' sayiminda '" + member.value() + "' adli uye yok / enum '" + name +
              "' has no member '" + member.value() + "'");
    const auto& payload = info.payloads[idx];
    const std::string shape = enum_variant_text(name, member.value(), payload);
    std::vector<std::unique_ptr<ASTNode>> args;
    if (payload.empty()) {
        if (check(TOKEN_LPAREN))
            error("'" + shape + "'" + tr_en(" veri tasimiyor; parantezsiz yaz",
                                            " carries no data; write it without parentheses"));
    } else {
        if (!match(TOKEN_LPAREN))
            error("'" + name + "." + member.value() + "'" +
                  tr_en(" veri ister: ", " needs its data: ") + shape);
        if (!check(TOKEN_RPAREN))
            do args.push_back(parse_expression()); while (match(TOKEN_COMMA));
        expect(TOKEN_RPAREN, "Expected ')' after arguments");
        if (args.size() != payload.size())
            error(shape + ": " + std::to_string(payload.size()) +
                  tr_en(" deger bekleniyordu, ", " value(s) expected, got ") +
                  std::to_string(args.size()) + tr_en(" verildi", "") + " at line " +
                  std::to_string(loc.line));
    }
    return std::make_unique<ASTNode>(
        FunctionCall(name + "." + member.value(), std::move(args), loc));
}

bool Parser::enum_pattern_ahead() const {
    return current().type() == TOKEN_IDENTIFIER && data_enum(current().value()) &&
           peek(1).type() == TOKEN_DOT;
}

// Alt desenler KATI: taninmayan bir ifade kodgen'de "hepsine uyar" sayilirdi.
std::unique_ptr<ASTNode> Parser::parse_enum_pattern(
    const std::function<std::unique_ptr<ASTNode>()>& sub_pattern, std::string* enum_name,
    std::string* member_name, bool* irrefutable) {
    using tulpar::i18n::tr_en;
    const SourceLocation loc(current().line(), current().column());
    const std::string name = current().value();
    const EnumInfo& info = *data_enum(name);
    advance();  // Sekil
    advance();  // .
    Token member = expect(TOKEN_IDENTIFIER, "Expected enum member name");
    const size_t idx = enum_member_index(info, member.value());
    if (idx >= info.members.size())
        error("'" + name + "' sayiminda '" + member.value() + "' adli uye yok / enum '" + name +
              "' has no member '" + member.value() + "'");
    const auto& payload = info.payloads[idx];
    const std::string shape = enum_variant_text(name, member.value(), payload);
    bool all = true;
    std::vector<std::pair<std::string, std::unique_ptr<ASTNode>>> fields;
    fields.emplace_back(enum_tag_field(name, info),
                        std::make_unique<ASTNode>(IntLiteral((long long)idx, loc)));
    if (payload.empty()) {
        if (check(TOKEN_LPAREN))
            error("'" + shape + "'" + tr_en(" veri tasimiyor; parantezsiz yaz",
                                            " carries no data; write it without parentheses"));
    } else {
        if (!match(TOKEN_LPAREN))
            error("'" + name + "." + member.value() + "'" +
                  tr_en(" deseni alanlarini ister (kullanmayacagini `_` ile gec): ",
                        " pattern needs its fields (use `_` for the ones you skip): ") + shape);
        size_t n = 0;
        do {
            const SourceLocation ploc(current().line(), current().column());
            std::unique_ptr<ASTNode> sub;
            const TulparTokenType t = current().type();
            const TulparTokenType next = peek(1).type();
            if (t == TOKEN_LBRACKET || t == TOKEN_LBRACE ||
                (t == TOKEN_IDENTIFIER && next == TOKEN_LBRACE)) {
                sub = sub_pattern();
                all = false;
            } else if (enum_pattern_ahead()) {
                sub = sub_pattern();
                all = false;
            } else if (t == TOKEN_IDENTIFIER && (next == TOKEN_COMMA || next == TOKEN_RPAREN)) {
                const std::string bind = current().value();
                if (bind != "_")
                    for (const auto& f : fields)
                        if (const auto* id = std::get_if<Identifier>(&f.second->value))
                            if (id->name == bind)
                                error("'" + bind + "'" +
                                      tr_en(" ayni desende iki kez baglandi",
                                            " is bound twice in the same pattern"));
                sub = std::make_unique<ASTNode>(Identifier(bind, ploc));
                advance();
            } else if (!check(TOKEN_RPAREN)) {
                const bool neg = match(TOKEN_MINUS);
                sub = parse_expression(kPrecBitOr);
                if (auto* il = std::get_if<IntLiteral>(&sub->value)) {
                    if (neg) il->value = -il->value;
                } else if (auto* fl = std::get_if<FloatLiteral>(&sub->value)) {
                    if (neg) fl->value = -fl->value;
                } else if (neg || !(std::holds_alternative<StringLiteral>(sub->value) ||
                                    std::holds_alternative<BoolLiteral>(sub->value) ||
                                    std::holds_alternative<NullLiteral>(sub->value))) {
                    error(shape + tr_en(" deseninde yalniz ad, `_`, sabit ya da ic desen olabilir",
                                        " pattern: only a name, `_`, a constant or a nested "
                                        "pattern is allowed"));
                }
                all = false;
            }
            if (sub) {
                if (n < payload.size()) fields.emplace_back(payload[n].slot, std::move(sub));
                n++;
            }
        } while (match(TOKEN_COMMA));
        expect(TOKEN_RPAREN, "Expected ')' after enum pattern");
        if (n != payload.size())
            error(shape + tr_en(" deseni ", " pattern needs ") + std::to_string(payload.size()) +
                  tr_en(" alan ister, ", " field(s), got ") + std::to_string(n) +
                  tr_en(" verildi (kullanmayacagini `_` ile gec)",
                        " (use `_` for the ones you skip)") +
                  " at line " + std::to_string(loc.line));
    }
    if (enum_name) *enum_name = name;
    if (member_name) *member_name = member.value();
    if (irrefutable) *irrefutable = all;
    ObjectLiteral obj(std::move(fields), loc);
    obj.type_name = name;
    return std::make_unique<ASTNode>(std::move(obj));
}

// ---- JENERIK (2026-11-26) ---------------------------------------------------
bool Parser::is_generic_param(const std::string& name) const {
    for (const auto& sc : generic_scopes_)
        for (const auto& p : sc)
            if (p == name) return true;
    return false;
}

// `<T, U>` — imlec '<' uzerinde.
std::vector<std::string> Parser::parse_type_params() {
    std::vector<std::string> out;
    advance();  // '<'
    do {
        Token t = expect(TOKEN_IDENTIFIER, "Expected type parameter name");
        for (const auto& o : out)
            if (o == t.value())
                error(std::string(tulpar::i18n::tr_en("tip parametresi yinelendi: '",
                                                      "duplicate type parameter: '")) +
                      t.value() + "' at line " + std::to_string(t.line()));
        out.push_back(t.value());
    } while (match(TOKEN_COMMA));
    expect(TOKEN_GREATER, "Expected '>' after type parameters");
    return out;
}

bool Parser::generic_call_ahead() const {
    size_t i = position_;
    if (i >= tokens_.size() || tokens_[i].type() != TOKEN_LESS) return false;
    int items = 0;
    for (i = i + 1; i < tokens_.size(); i++) {
        const TulparTokenType t = tokens_[i].type();
        if (t == TOKEN_GREATER) break;
        if (t == TOKEN_IDENTIFIER || t == TOKEN_INT_TYPE || t == TOKEN_FLOAT_TYPE ||
            t == TOKEN_STR_TYPE || t == TOKEN_BOOL_TYPE || t == TOKEN_JSON_TYPE ||
            t == TOKEN_ARRAY_TYPE || t == TOKEN_VAR) { items++; continue; }
        if (t == TOKEN_LBRACKET || t == TOKEN_RBRACKET || t == TOKEN_COMMA) continue;
        return false;
    }
    return items > 0 && i + 1 < tokens_.size() && tokens_[i + 1].type() == TOKEN_LPAREN;
}

void Parser::prescan_generic_structs() {
    for (size_t i = 0; i + 3 < tokens_.size(); i++) {
        if (tokens_[i].type() == TOKEN_FUNC && tokens_[i + 1].type() == TOKEN_IDENTIFIER &&
            tokens_[i + 2].type() == TOKEN_LESS) {
            size_t n = 0;
            for (size_t k = i + 3; k < tokens_.size() && tokens_[k].type() != TOKEN_GREATER; k++)
                if (tokens_[k].type() == TOKEN_IDENTIFIER) n++;
            generic_funcs_[tokens_[i + 1].value()] = n;
        }
        if (tokens_[i].type() == TOKEN_TYPE_KW && tokens_[i + 1].type() == TOKEN_IDENTIFIER &&
            tokens_[i + 2].type() == TOKEN_LESS) {
            size_t n = 0;
            for (size_t k = i + 3; k < tokens_.size() && tokens_[k].type() != TOKEN_GREATER; k++)
                if (tokens_[k].type() == TOKEN_IDENTIFIER) n++;
            generic_structs_[tokens_[i + 1].value()] = n;
        }
    }
}

const long long* Parser::enum_member_value(const std::string& enum_name,
                                           const std::string& member) const {
    auto it = enums_.find(enum_name);
    if (it == enums_.end()) return nullptr;
    for (const auto& m : it->second.members) {
        if (m.first == member) return &m.second;
    }
    return nullptr;
}

// enum Ad { UYE, UYE = SAYI, ... }   (sondaki virgul ve `};` serbest)
// Uye degeri verilmezse bir oncekinin +1'i; ilk uye 0. Yalniz tamsayi
// sabiti (istege bagli `-`): ifade yok, cunku degerler AYRISTIRMA aninda
// bilinmek zorunda (on tarama + katlama).
std::unique_ptr<ASTNode> Parser::parse_enum_decl() {
    SourceLocation loc(current().line(), current().column());
    const size_t decl_tok = position_;
    advance(); // 'enum'

    // Yalniz ust duzey: fonksiyon icindeki bir enum on taramada da tabloya
    // girer ve dosya geneline sizardi — kapsam yaniltici olurdu.
    if (decl_scopes_.size() != 1) {
        error("'enum' yalnizca ust duzeyde bildirilebilir / "
              "'enum' may only be declared at top level");
    }

    Token name_tok = expect(TOKEN_IDENTIFIER,
                            "'enum' sonrasi ad bekleniyordu / Expected enum name after 'enum'");
    const std::string name = name_tok.value();
    auto known = enums_.find(name);
    if (known != enums_.end() && known->second.decl_token != decl_tok) {
        error("'" + name + "' sayimi yeniden tanimlandi / enum '" + name +
              "' redeclared");
    }

    if (check(TOKEN_LESS))
        error("'" + name + "'" +
              tulpar::i18n::tr_en(": jenerik enum henuz yok; yuk alanini `json` yaz",
                                  ": generic enums are not supported yet; use a `json` payload"));
    EnumDecl decl(name, loc);
    expect(TOKEN_LBRACE, "enum adindan sonra '{' bekleniyordu / Expected '{' after enum name");
    if (data_enum(name)) return parse_data_enum_body(name, loc, decl_tok);

    long long next = 0;
    while (!check(TOKEN_RBRACE) && !is_at_end()) {
        Token member = expect(TOKEN_IDENTIFIER,
                              "enum uyesi adi bekleniyordu / Expected enum member name");
        long long value = next;
        if (match(TOKEN_ASSIGN)) {
            const bool neg = match(TOKEN_MINUS);
            if (!check(TOKEN_INT_LITERAL)) {
                error("enum uyesi yalnizca TAMSAYI sabiti alabilir / "
                      "enum member value must be an integer literal");
            }
            value = enum_int_literal(current().value());
            if (neg) value = -value;
            advance();
        }
        for (const auto& m : decl.members) {
            if (m.first == member.value()) {
                error("'" + name + "' sayiminda '" + member.value() +
                      "' uyesi yinelendi / duplicate enum member '" +
                      member.value() + "' in '" + name + "'");
            }
        }
        decl.members.emplace_back(member.value(), value);
        next = value + 1;
        if (!match(TOKEN_COMMA)) break;
    }
    expect(TOKEN_RBRACE, "enum govdesinden sonra '}' bekleniyordu / Expected '}' after enum body");
    match(TOKEN_SEMICOLON);  // `};` de kabul

    // Tabloyu KESIN sonucla guncelle: on tarama hatali bir govdede erken
    // durmus olabilir; asil kaynak bu ayristirma.
    EnumInfo& info = enums_[name];
    info.members = decl.members;
    info.decl_token = decl_tok;

    return std::make_unique<ASTNode>(std::move(decl));
}

std::unique_ptr<ASTNode> Parser::parse_if_statement() {
    SourceLocation loc(current().line(), current().column());
    advance(); // consume 'if'
    
    expect(TOKEN_LPAREN, "Expected '(' after 'if'");
    auto condition = parse_expression();
    expect(TOKEN_RPAREN, "Expected ')' after condition");
    
    auto then_branch = parse_statement();
    reject_pending();
    
    std::unique_ptr<ASTNode> else_branch = nullptr;
    if (match(TOKEN_ELSE)) {
        else_branch = parse_statement();
        reject_pending();
    }
    
    return std::make_unique<ASTNode>(
        IfStatement(std::move(condition), std::move(then_branch),
                    std::move(else_branch), loc)
    );
}

std::unique_ptr<ASTNode> Parser::parse_while_loop() {
    SourceLocation loc(current().line(), current().column());
    advance(); // consume 'while'
    
    expect(TOKEN_LPAREN, "Expected '(' after 'while'");
    auto condition = parse_expression();
    expect(TOKEN_RPAREN, "Expected ')' after condition");
    
    auto body = parse_statement();
    reject_pending();
    
    return std::make_unique<ASTNode>(
        WhileLoop(std::move(condition), std::move(body), loc)
    );
}

std::unique_ptr<ASTNode> Parser::parse_for_loop() {
    SourceLocation loc(current().line(), current().column());
    advance(); // consume 'for'
    
    expect(TOKEN_LPAREN, "Expected '(' after 'for'");
    
    // Check for for-in loop
    if (check(TOKEN_IDENTIFIER)) {
        size_t saved_pos = position_;
        Token id = current();
        advance();
        
        if (check(TOKEN_IN)) {
            // for-in loop
            advance();
            auto iterable = parse_expression();
            expect(TOKEN_RPAREN, "Expected ')' after for-in");
            // Dongu degiskeni kendi kapsaminda, const DEGIL.
            struct ScopeGuard {
                Parser* p;
                explicit ScopeGuard(Parser* pp) : p(pp) { p->scope_push(); }
                ~ScopeGuard() { p->scope_pop(); }
            } in_guard(this);
            scope_declare(id.value(), false);
            auto body = parse_statement();
            reject_pending();
            
            return std::make_unique<ASTNode>(
                ForInLoop(id.value(), std::move(iterable), std::move(body), loc)
            );
        }
        
        // Not for-in, restore position
        position_ = saved_pos;
    }
    
    // Regular for loop
    auto init = parse_statement();
    reject_pending();
    auto condition = parse_expression();
    expect(TOKEN_SEMICOLON, "Expected ';' after condition");

    // Artim bir ifade (i++), bir atama (i = i + 1) ya da bilesik atama
    // (i += 3, i -= 2, i <<= 1, a[k] += 1) olabilir.
    //
    // Bilesik bicim 2026-10-02'ye kadar burada HIC tanınmıyordu: artim
    // parse_expression()'a gidiyor, `+=` bir ikili islec olmadigi icin orada
    // duruyor ve "for ifadelerinden sonra ')' bekleniyordu" hatasi veriyordu
    // — deyim olarak (`i += 3;`) gecerli olan yazim for basliginda reddediliyordu.
    //
    // Ad hedefinde `i op= e` -> `i = i op e` seker acmasi yapiliyor (deyim
    // yolundaki bit bicimleriyle ayni): hedef bir ad, iki kez degerlendirme
    // yok; ve dongu planlari (int/float surumu #432/#438, struct dizisi
    // surumu #453, sinir sinavi) artimi `i = i + K` biciminde taniyor — seker
    // acilmasa `i += K` yazan dongu her birinden sessizce dusup genel yola
    // kalirdi. Kutulu/dizgi anlamlari ayni: `+=` codegen'i de islemi
    // vm_binary_op'a ya da ayni yerel tamsayi islemine yaptiriyor.
    std::unique_ptr<ASTNode> increment;
    auto is_compound_tok = [](TulparTokenType t) {
        return t == TOKEN_PLUS_EQUAL || t == TOKEN_MINUS_EQUAL ||
               t == TOKEN_MULTIPLY_EQUAL || t == TOKEN_DIVIDE_EQUAL ||
               t == TOKEN_MODULO_EQUAL || is_bitwise_compound(t);
    };
    if (check(TOKEN_IDENTIFIER) &&
        (peek().type() == TOKEN_ASSIGN || is_compound_tok(peek().type()))) {
        SourceLocation iloc(current().line(), current().column());
        Token name_tok = current();
        const TulparTokenType op = peek().type();
        reject_const_write(name_tok);
        advance(); // identifier
        advance(); // '=' / '+=' / ...
        auto value = parse_expression();
        if (op != TOKEN_ASSIGN) {
            const TulparTokenType base =
                is_bitwise_compound(op) ? bitwise_compound_base(op)
                : op == TOKEN_PLUS_EQUAL     ? TOKEN_PLUS
                : op == TOKEN_MINUS_EQUAL    ? TOKEN_MINUS
                : op == TOKEN_MULTIPLY_EQUAL ? TOKEN_MULTIPLY
                : op == TOKEN_DIVIDE_EQUAL   ? TOKEN_DIVIDE
                                             : TOKEN_MODULO;
            auto lhs = std::make_unique<ASTNode>(
                Identifier(name_tok.value(), iloc));
            value = std::make_unique<ASTNode>(
                BinaryOp(std::move(lhs), std::move(value), base, iloc));
        }
        increment = std::make_unique<ASTNode>(
            Assignment(name_tok.value(), std::move(value), iloc)
        );
    } else {
        increment = parse_expression();
        // `a[k] = e` / `a[k] += e`: deyim yolundaki karmasik-lvalue dalinin
        // aynisi — kap/indis BIR KEZ degerlendirilsin diye seker acilmiyor.
        const TulparTokenType t = current().type();
        if (increment && (t == TOKEN_ASSIGN || is_compound_tok(t)) &&
            std::holds_alternative<ArrayAccess>(increment->value)) {
            SourceLocation iloc(current().line(), current().column());
            advance(); // '=' / '+=' / ...
            auto value = parse_expression();
            if (t == TOKEN_ASSIGN) {
                increment = std::make_unique<ASTNode>(
                    Assignment(std::move(increment), std::move(value), iloc));
            } else {
                increment = std::make_unique<ASTNode>(
                    CompoundAssign(std::move(increment), t, std::move(value), iloc));
            }
        }
    }

    expect(TOKEN_RPAREN, "Expected ')' after for clauses");

    // Heuristic: catch the swapped-clauses mistake where a user writes
    //
    //     for (int i = 0; i++; i < 10) { ... }
    //
    // instead of `for (init; cond; update)`. With the slots swapped the
    // condition is a postfix `++`/`--` which evaluates to the OLD value
    // (0 the first iteration → falsy), the loop body never runs, and
    // the user sees an empty prompt with no error. We emit a non-fatal
    // hint so the failure mode is at least visible. Only fires on the
    // exact suspicious shape (mutation in cond + comparison in update),
    // so legitimate uses like `for (i; mutate(); i = i+1)` aren't
    // flagged.
    if (condition && increment) {
        bool cond_is_mutation =
            std::holds_alternative<IncrementOp>(condition->value) ||
            std::holds_alternative<DecrementOp>(condition->value);
        bool upd_is_comparison = false;
        if (std::holds_alternative<BinaryOp>(increment->value)) {
            const auto& bo = std::get<BinaryOp>(increment->value);
            upd_is_comparison =
                bo.op == TOKEN_LESS || bo.op == TOKEN_GREATER ||
                bo.op == TOKEN_LESS_EQUAL || bo.op == TOKEN_GREATER_EQUAL ||
                bo.op == TOKEN_EQUAL || bo.op == TOKEN_NOT_EQUAL;
        }
        if (cond_is_mutation && upd_is_comparison) {
            std::fprintf(stderr, "%s: %s\n",
                         tulpar::i18n::tr_en("uyari", "warning"),
                         tulpar::i18n::tr_en(
                             "for-dongusu kosulu ve guncellemesi yer degistirmis "
                             "gorunuyor — beklenen: for (init; kosul; guncelleme)",
                             "for-loop condition and update look swapped — "
                             "expected: for (init; condition; update)"));
        }
    }

    auto body = parse_statement();
    reject_pending();

    return std::make_unique<ASTNode>(
        ForLoop(std::move(init), std::move(condition),
                std::move(increment), std::move(body), loc)
    );
}

std::unique_ptr<ASTNode> Parser::parse_return_statement() {
    SourceLocation loc(current().line(), current().column());
    advance(); // consume 'return'
    
    std::unique_ptr<ASTNode> value = nullptr;
    std::vector<std::unique_ptr<ASTNode>> values;  // `return a, b;`
    if (!check(TOKEN_SEMICOLON)) {
        value = parse_expression();
        while (match(TOKEN_COMMA)) {
            if (values.empty()) values.push_back(std::move(value));
            values.push_back(parse_expression());
        }
    }
    
    expect(TOKEN_SEMICOLON, "Expected ';' after return");

    if (!values.empty()) {
        // COKLU DONUS (P0.1): `return a, b;`
        //   -> { __T __rN; __rN._0 = a; __rN._1 = b; return __rN; }
        // Blok kapsami sorun degil: kapsam donuste zaten bitiyor.
        if (current_tuple_types_.empty()) {
            error("coklu 'return' yalnizca coklu donus bildiren fonksiyonda "
                  "(`func f(): (T, T)`) yazilabilir / multiple return values "
                  "require a tuple return type `: (T, T)`");
        }
        if (values.size() != current_tuple_types_.size()) {
            error("'return' " + std::to_string(values.size()) +
                  " deger veriyor, fonksiyon " +
                  std::to_string(current_tuple_types_.size()) +
                  " tip bildirdi / return gives " + std::to_string(values.size()) +
                  " values, function declares " +
                  std::to_string(current_tuple_types_.size()));
        }
        const std::string sname = tuple_struct_name(current_tuple_types_);
        const std::string tmp = "__r" + std::to_string(tuple_tmp_counter_++);
        std::vector<std::unique_ptr<ASTNode>> stmts;
        stmts.push_back(make_tuple_temp_decl(tmp, sname, nullptr, loc));
        for (size_t i = 0; i < values.size(); i++) {
            stmts.push_back(std::make_unique<ASTNode>(
                Assignment(make_tuple_field(tmp, i, loc), std::move(values[i]), loc)));
        }
        stmts.push_back(std::make_unique<ASTNode>(
            ReturnStatement(std::make_unique<ASTNode>(Identifier(tmp, loc)), loc)));
        return std::make_unique<ASTNode>(Block(std::move(stmts), loc));
    }
    
    return std::make_unique<ASTNode>(
        ReturnStatement(std::move(value), loc)
    );
}

std::unique_ptr<ASTNode> Parser::parse_break_statement() {
    SourceLocation loc(current().line(), current().column());
    advance();
    expect(TOKEN_SEMICOLON, "Expected ';' after break");
    return std::make_unique<ASTNode>(BreakStatement(loc));
}

std::unique_ptr<ASTNode> Parser::parse_continue_statement() {
    SourceLocation loc(current().line(), current().column());
    advance();
    expect(TOKEN_SEMICOLON, "Expected ';' after continue");
    return std::make_unique<ASTNode>(ContinueStatement(loc));
}

std::unique_ptr<ASTNode> Parser::parse_try_catch() {
    SourceLocation loc(current().line(), current().column());
    advance(); // consume 'try'
    
    auto try_block = parse_block();
    
    expect(TOKEN_CATCH, "Expected 'catch' after try block");
    expect(TOKEN_LPAREN, "Expected '(' after 'catch'");
    Token catch_var = expect(TOKEN_IDENTIFIER, "Expected exception variable name");
    expect(TOKEN_RPAREN, "Expected ')' after exception variable");

    // Yakalama degiskeni catch blogunun kapsaminda, const DEGIL.
    std::unique_ptr<ASTNode> catch_block;
    {
        struct ScopeGuard {
            Parser* p;
            explicit ScopeGuard(Parser* pp) : p(pp) { p->scope_push(); }
            ~ScopeGuard() { p->scope_pop(); }
        } c_guard(this);
        scope_declare(catch_var.value(), false);
        catch_block = parse_block();
    }
    
    std::unique_ptr<ASTNode> finally_block = nullptr;
    if (match(TOKEN_FINALLY)) {
        finally_block = parse_block();
    }
    
    return std::make_unique<ASTNode>(
        TryCatch(std::move(try_block), catch_var.value(),
                 std::move(catch_block), std::move(finally_block), loc)
    );
}

std::unique_ptr<ASTNode> Parser::parse_throw_statement() {
    SourceLocation loc(current().line(), current().column());
    advance(); // consume 'throw'
    
    auto expression = parse_expression();
    expect(TOKEN_SEMICOLON, "Expected ';' after throw");
    
    return std::make_unique<ASTNode>(
        ThrowStatement(std::move(expression), loc)
    );
}

std::unique_ptr<ASTNode> Parser::parse_import_statement() {
    SourceLocation loc(current().line(), current().column());
    advance(); // consume 'import'

    Token path_tok = expect(TOKEN_STRING_LITERAL, "Expected string literal after import");

    // Optional `as <alias>` — `as` is a contextual identifier rather than a
    // reserved keyword so existing user code that happens to define a
    // variable / function called `as` still parses unchanged.
    std::string alias;
    if (check(TOKEN_IDENTIFIER) && current().value() == "as") {
        advance(); // consume 'as'
        Token alias_tok = expect(TOKEN_IDENTIFIER,
                                 "Expected alias identifier after 'as'");
        alias = alias_tok.value();
    }

    expect(TOKEN_SEMICOLON, "Expected ';' after import");

    return std::make_unique<ASTNode>(
        ImportStatement(path_tok.value(), alias, loc)
    );
}

std::unique_ptr<ASTNode> Parser::parse_block() {
    SourceLocation loc(current().line(), current().column());
    expect(TOKEN_LBRACE, "Expected '{'");

    // RAII sart: error() FIRLATIYOR. Duz push/pop yazilsaydi ilk ayristirma
    // hatasindan sonra yigin bir seviye sisman kalirdi ve ayni dosyadaki
    // sonraki const aramalari yanlis kapsaga bakardi.
    struct ScopeGuard {
        Parser* p;
        explicit ScopeGuard(Parser* pp) : p(pp) { p->scope_push(); }
        ~ScopeGuard() { p->scope_pop(); }
    } guard(this);

    std::vector<std::unique_ptr<ASTNode>> statements;
    
    while (!check(TOKEN_RBRACE) && !is_at_end()) {
        statements.push_back(parse_statement());
        drain_pending(statements);
    }
    
    expect(TOKEN_RBRACE, "Expected '}'");
    
    return std::make_unique<ASTNode>(Block(std::move(statements), loc));
}

std::unique_ptr<ASTNode> Parser::parse_expression_statement() {
    // COKLU ATAMA (P0.1): `dx, dz = f(...);` — ileri bakis IDENT (, IDENT)+ =
    if (check(TOKEN_IDENTIFIER) && peek().type() == TOKEN_COMMA) {
        int k = 1;
        bool shape = true;
        while (peek(k).type() == TOKEN_COMMA) {
            if (peek(k + 1).type() != TOKEN_IDENTIFIER) { shape = false; break; }
            k += 2;
        }
        if (shape && peek(k).type() == TOKEN_ASSIGN) {
            return parse_tuple_assignment();
        }
    }

    // Assignment / compound assignment statement fast path
    if (check(TOKEN_IDENTIFIER)) {
        const Token name_tok = current();
        const TulparTokenType next_type = peek().type();
        if (next_type == TOKEN_ASSIGN ||
            next_type == TOKEN_PLUS_EQUAL ||
            next_type == TOKEN_MINUS_EQUAL ||
            next_type == TOKEN_MULTIPLY_EQUAL ||
            next_type == TOKEN_DIVIDE_EQUAL ||
            next_type == TOKEN_MODULO_EQUAL ||
            is_bitwise_compound(next_type)) {
            // G5: `const` yeniden atanamaz. Bu SERT bir ayristirma hatasi —
            // `--strict` bayragina bagli degil.
            reject_const_write(name_tok);
            SourceLocation loc(name_tok.line(), name_tok.column());
            advance(); // identifier
            advance(); // assignment operator
            auto value = parse_expression();
            expect(TOKEN_SEMICOLON, "Expected ';' after expression");

            if (next_type == TOKEN_ASSIGN) {
                return std::make_unique<ASTNode>(
                    Assignment(name_tok.value(), std::move(value), loc)
                );
            }
            // ATAMALI BIT BICIMLERI BURADA SEKER ACILIYOR:
            //   `x &= y;`  ->  `x = x & y;`
            //
            // Neden CompoundAssign dugumu uretilmiyor: o dugumun KUTULU
            // yolu (llvm_backend.cpp AST_COMPOUND_ASSIGN) islemi
            // `vm_binary_op`'a yaptiriyor — bit tokenlarini TANIMAYAN ve
            // onceden derlenmis web/android arsivlerinde de duran bir
            // fonksiyona. Seker acmak islemi normal BinaryOp yoluna
            // sokuyor, yani tek bir uretim yolu kaliyor.
            //
            // Hedef bir DEGISKEN ADI oldugu icin iki kez degerlendirme
            // sorunu yok.
            //
            // `a[i] &= y` BASKA bir yoldan geliyor (asagidaki karmasik-lvalue
            // dali): orada seker acilmiyor, CompoundAssign dugumu uretiliyor
            // ve codegen kabi/indisi BIR KEZ degerlendirip bit islemini
            // yerinde emit ediyor (codegen_elem_compound). Yani `a[f()] &= 1`
            // icinde `f()` bir kez calisir ve vm_binary_op'a hic ugranmaz.
            if (is_bitwise_compound(next_type)) {
                auto lhs = std::make_unique<ASTNode>(
                    Identifier(name_tok.value(), loc));
                auto combined = std::make_unique<ASTNode>(
                    BinaryOp(std::move(lhs), std::move(value),
                             bitwise_compound_base(next_type), loc));
                return std::make_unique<ASTNode>(
                    Assignment(name_tok.value(), std::move(combined), loc)
                );
            }
            return std::make_unique<ASTNode>(
                CompoundAssign(name_tok.value(), next_type, std::move(value), loc)
            );
        }
    }

    auto expr = parse_expression();

    // Complex-lvalue assignment:  arr[i] = val;  obj["k"]["k2"] = val;
    // ve bilesik bicimi:           arr[i] += val;  obj["k"] *= 2;
    // Ikisi de yalniz ArrayAccess hedefinde gecerli; baska lvalue'lar
    // asagidaki hata yoluna dusuyor.
    {
        const TulparTokenType t = current().type();
        const bool is_plain = (t == TOKEN_ASSIGN);
        const bool is_compound =
            (t == TOKEN_PLUS_EQUAL || t == TOKEN_MINUS_EQUAL ||
             t == TOKEN_MULTIPLY_EQUAL || t == TOKEN_DIVIDE_EQUAL ||
             t == TOKEN_MODULO_EQUAL || is_bitwise_compound(t));
        if ((is_plain || is_compound) &&
            std::holds_alternative<ArrayAccess>(expr->value)) {
            SourceLocation loc(current().line(), current().column());
            advance(); // consume '=' / '+=' / ...
            auto value = parse_expression();
            expect(TOKEN_SEMICOLON, "Expected ';' after assignment");
            if (is_plain) {
                return std::make_unique<ASTNode>(
                    Assignment(std::move(expr), std::move(value), loc)
                );
            }
            return std::make_unique<ASTNode>(
                CompoundAssign(std::move(expr), t, std::move(value), loc)
            );
        }
    }

    expect(TOKEN_SEMICOLON, "Expected ';' after expression");
    return expr;
}

// ============================================================================
// Expression Parsing
// ============================================================================

std::unique_ptr<ASTNode> Parser::parse_expression(int precedence) {
    auto left = parse_unary();

    while (!is_at_end()) {
        TulparTokenType op = current().type();
        int op_prec = get_precedence(op);

        if (op_prec <= precedence) {
            break;
        }

        advance(); // consume operator
        auto right = parse_expression(op_prec);

        SourceLocation loc(current().line(), current().column());
        left = std::make_unique<ASTNode>(
            BinaryOp(std::move(left), std::move(right), op, loc)
        );
    }

    // Ternary conditional `cond ? then : else` — the loosest operator (binds
    // below `||`), so it is recognised only at the top-level call (precedence
    // floor 0); the RHS of any binary operator runs with precedence > 0 and
    // therefore never swallows a `?`. Both branches are parsed with the full
    // (precedence 0) expression parser, which makes nesting right-associative:
    //   `a ? b : c ? d : e`  →  `a ? b : (c ? d : e)`
    //   `a ? b ? c : d : e`  →  `a ? (b ? c : d) : e`
    if (precedence == 0 && current().type() == TOKEN_QUESTION) {
        SourceLocation loc(current().line(), current().column());
        advance(); // consume '?'
        auto then_branch = parse_expression();          // full expr (allows nesting)
        expect(TOKEN_COLON, "Ternary ifadesinde '?' sonrası ':' bekleniyor "
                            "(cond ? a : b) / Ternary expression expects ':' after '?'");
        auto else_branch = parse_expression();          // right-associative
        left = std::make_unique<ASTNode>(
            TernaryOp(std::move(left), std::move(then_branch),
                      std::move(else_branch), loc)
        );
    }

    return left;
}

std::unique_ptr<ASTNode> Parser::parse_unary() {
    // `~x` — bit DEGIL. `!x` (mantiksal degil) ile ayni baglama gucunde.
    if (match(TOKEN_MINUS) || match(TOKEN_BANG) || match(TOKEN_BIT_NOT)) {
        SourceLocation loc(current().line(), current().column());
        TulparTokenType op = peek(-1).type();
        auto operand = parse_unary();
        return std::make_unique<ASTNode>(UnaryOp(std::move(operand), op, loc));
    }
    // `await <expr>` — suspends the current coroutine until the awaited
    // promise settles, yielding its value. Represented as a UnaryOp with op
    // TOKEN_AWAIT; the AST→C conversion lowers it to AST_AWAIT.
    if (match(TOKEN_AWAIT)) {
        SourceLocation loc(current().line(), current().column());
        auto operand = parse_unary();
        return std::make_unique<ASTNode>(UnaryOp(std::move(operand), TOKEN_AWAIT, loc));
    }

    // Postfix (call, index, ++/--) bagdas operand'a ait — binary operandi
    // her zaman primary+postfix bicimde olmali ki 'f(x) + g(y)' calissin.
    return parse_postfix(parse_primary());
}

std::unique_ptr<ASTNode> Parser::build_tstring(const std::string& tmpl,
                                               SourceLocation loc) {
    // Start the chain with "" so the whole expression is string-typed even when
    // it begins with (or is only) an interpolation: `"" + expr` coerces expr to
    // its string form (string-concat coerces non-string operands).
    std::unique_ptr<ASTNode> acc =
        std::make_unique<ASTNode>(StringLiteral("", loc));

    auto append = [&](std::unique_ptr<ASTNode> part) {
        acc = std::make_unique<ASTNode>(
            BinaryOp(std::move(acc), std::move(part), TOKEN_PLUS, loc));
    };

    std::string lit; // current literal run (escapes already processed)
    auto flush_lit = [&]() {
        if (!lit.empty()) {
            append(std::make_unique<ASTNode>(StringLiteral(lit, loc)));
            lit.clear();
        }
    };

    size_t i = 0, n = tmpl.size();
    while (i < n) {
        char c = tmpl[i];
        if (c == '\\' && i + 1 < n) {
            char e = tmpl[i + 1];
            switch (e) {
                case 'n': lit += '\n'; break;
                case 't': lit += '\t'; break;
                case 'r': lit += '\r'; break;
                case '\\': lit += '\\'; break;
                case '"': lit += '"'; break;
                case 'e': lit += '\x1b'; break; // ESC — ANSI escape sequences
                case 'b': lit += '\b'; break;   // duz dizgiyle ayni kacislar (lexer.cpp read_string)
                case 'f': lit += '\f'; break;
                case 'v': lit += '\v'; break;
                case 'a': lit += '\a'; break;
                case '0': lit += '\0'; break;
                case '{': lit += '{'; break; // literal brace via \{
                case '}': lit += '}'; break;
                default: lit += e; break;
            }
            i += 2;
            continue;
        }
        if (c == '{') {
            flush_lit();
            // Capture up to the matching '}', skipping inner string literals so
            // their braces/quotes don't confuse depth tracking.
            size_t j = i + 1;
            int depth = 1;
            std::string expr;
            while (j < n && depth > 0) {
                char d = tmpl[j];
                if (d == '"') {
                    expr += d; j++;
                    while (j < n && tmpl[j] != '"') {
                        if (tmpl[j] == '\\' && j + 1 < n) {
                            expr += tmpl[j]; expr += tmpl[j + 1]; j += 2; continue;
                        }
                        expr += tmpl[j]; j++;
                    }
                    if (j < n) { expr += tmpl[j]; j++; } // closing "
                    continue;
                }
                if (d == '{') { depth++; expr += d; j++; continue; }
                if (d == '}') { depth--; if (depth == 0) { j++; break; } expr += d; j++; continue; }
                expr += d; j++;
            }
            i = j;
            // Lex + parse the interpolation expression independently, then splice
            // its AST into the concat chain.
            Lexer sub_lexer(expr);
            std::vector<Token> sub_tokens;
            Token tk = sub_lexer.next_token();
            while (tk.type() != TOKEN_EOF) {
                sub_tokens.push_back(tk);
                tk = sub_lexer.next_token();
            }
            sub_tokens.push_back(tk); // EOF
            if (sub_tokens.size() > 1) { // skip empty `{}`
                Parser sub_parser(sub_tokens);
                auto node = sub_parser.parse_expression();
                if (node) append(std::move(node));
            }
            continue;
        }
        lit += c;
        i++;
    }
    flush_lit();
    return acc;
}

std::unique_ptr<ASTNode> Parser::parse_primary() {
    SourceLocation loc(current().line(), current().column());

    // ------------------------------------------------------------------
    // G1 — TIP ADI CAGRI KONUMUNDA DONUSTURUCUDUR: `int(x)`, `float(x)`,
    // `str(x)`, `bool(x)` (ve Turkce yazimlari: `tamsayi(x)`, `ondalik(x)`,
    // `metin(x)`, `mantiksal(x)` — ayni tokenlar).
    //
    // Neden gerekiyordu: `int`/`float` ANAHTAR KELIME oldugu icin `float(x)`
    // ayrisamiyordu (tulpar-engine: docs/FAZ8.md T19). Her dilde bulunan bu yazim
    // olmadan shader alt kumesi `f32(x)` gibi takma adlarla dolanmak
    // zorundaydi.
    //
    // Yeni bir builtin EKLENMIYOR: mevcut `toInt`/`toFloat`/`toString`/
    // `toBool` ailesine YONLENDIRILIYOR. Bu bilerek: iki ayri donusum yolu
    // olsaydi biri otekinden farkli davranmaya baslar ve fark ancak kenar
    // durumda (bos metin, tasma) gorulurdu. `toInt(x)` yazimi aynen
    // calismaya devam ediyor ve ikisi AYNI dugumu uretiyor.
    //
    // Yalniz hemen ardindan '(' geliyorsa tetikleniyor; `int x = 5;` gibi
    // bildirimler etkilenmiyor (orada sonraki token bir tanimlayici).
    if (peek().type() == TOKEN_LPAREN) {
        const char *conv = nullptr;
        switch (current().type()) {
        case TOKEN_INT_TYPE:   conv = "toInt";    break;
        case TOKEN_FLOAT_TYPE: conv = "toFloat";  break;
        case TOKEN_STR_TYPE:   conv = "toString"; break;
        case TOKEN_BOOL_TYPE:  conv = "toBool";   break;
        default: break;
        }
        if (conv) {
            advance();  // tip adini tuket; '(' parse_postfix'e kaliyor
            // Cagriyi BURADA kurmuyoruz: Identifier dondurup normal cagri
            // yolunu (parse_postfix) kullaniyoruz, boylece adlandirilmis
            // arguman / zincirleme gibi her sey bedava geliyor.
            return std::make_unique<ASTNode>(Identifier(conv, loc));
        }
    }

    // Rust-style match expression: `match subject { pat => body, _ => body }`.
    // Parsed in primary position so it works both as a statement and as an
    // expression (e.g. `str g = match score { 90 => "A", _ => "F" };`).
    if (check(TOKEN_MATCH)) {
        advance(); // consume 'match'
        auto subject = parse_expression();
        expect(TOKEN_LBRACE, "Expected '{' after match subject");
        // Destructuring sub-pattern parser (recursive for nesting). Used for
        // array (`[a, ..rest]`) and struct/object (`Point{x, y: 0}`) patterns.
        // A bare identifier inside a destructuring pattern is a BINDING (it
        // names the extracted element/field); a literal is a constraint; `_`
        // ignores the slot. Nested array/object patterns recurse.
        std::function<std::unique_ptr<ASTNode>()> parse_pattern =
            [&]() -> std::unique_ptr<ASTNode> {
            SourceLocation ploc(current().line(), current().column());
            if (enum_pattern_ahead())
                return parse_enum_pattern(parse_pattern, nullptr, nullptr, nullptr);
            // Array pattern: [p0, p1, ..rest]
            if (check(TOKEN_LBRACKET)) {
                advance();
                std::vector<std::unique_ptr<ASTNode>> elems;
                while (!check(TOKEN_RBRACKET) && !check(TOKEN_EOF)) {
                    if (check(TOKEN_DOTDOT)) {
                        // Rest binding `..name` (name optional; defaults to _).
                        SourceLocation rloc(current().line(), current().column());
                        advance();
                        std::string rname = "_";
                        if (check(TOKEN_IDENTIFIER)) { rname = current().value(); advance(); }
                        auto id = std::make_unique<ASTNode>(Identifier(rname, rloc));
                        elems.push_back(std::make_unique<ASTNode>(
                            UnaryOp(std::move(id), TOKEN_DOTDOT, rloc)));
                    } else {
                        elems.push_back(parse_pattern());
                    }
                    if (!match(TOKEN_COMMA)) break;
                }
                expect(TOKEN_RBRACKET, "Expected ']' to close array pattern");
                return std::make_unique<ASTNode>(ArrayLiteral(std::move(elems), ploc));
            }
            // Struct/object pattern: `TypeName{...}` or anonymous `{...}`.
            bool named = check(TOKEN_IDENTIFIER) && current().value() != "_" &&
                         peek().type() == TOKEN_LBRACE;
            if (check(TOKEN_LBRACE) || named) {
                std::string type_name;
                if (named) { type_name = current().value(); advance(); }
                expect(TOKEN_LBRACE, "Expected '{' in struct pattern");
                std::vector<std::pair<std::string, std::unique_ptr<ASTNode>>> fields;
                while (!check(TOKEN_RBRACE) && !check(TOKEN_EOF)) {
                    std::string key =
                        expect(TOKEN_IDENTIFIER, "Expected field name in struct pattern").value();
                    std::unique_ptr<ASTNode> sub;
                    if (match(TOKEN_COLON)) {
                        sub = parse_pattern();   // `key: <subpattern>`
                    } else {
                        // Shorthand `key` binds a local named `key`.
                        SourceLocation kloc(current().line(), current().column());
                        sub = std::make_unique<ASTNode>(Identifier(key, kloc));
                    }
                    fields.emplace_back(key, std::move(sub));
                    if (!match(TOKEN_COMMA)) break;
                }
                expect(TOKEN_RBRACE, "Expected '}' to close struct pattern");
                auto obj = ObjectLiteral(std::move(fields), ploc);
                obj.type_name = type_name;
                return std::make_unique<ASTNode>(std::move(obj));
            }
            // Leaf: binding identifier, `_`, or a literal constraint.
            return parse_expression();
        };

        std::vector<MatchArm> arms;
        // Veri tasiyan enum kollari: tamlik AYRISTIRMADA ve HATA olarak
        // denetlenir (duz enum'da uyari — orada eski kod kirilirdi).
        std::string match_enum;
        std::vector<std::string> covered;
        bool has_wildcard = false, has_other = false;
        while (!check(TOKEN_RBRACE) && !check(TOKEN_EOF)) {
            MatchArm arm;
            // `_` wildcard (lexes as an identifier), or one-or-more pattern
            // atoms separated by `|`. Each atom may be a literal or an
            // inclusive range `lo..hi`. Multiple atoms are wrapped in a Block
            // (codegen treats it as "match if any atom matches").
            bool is_destructure =
                check(TOKEN_LBRACKET) || check(TOKEN_LBRACE) ||
                (check(TOKEN_IDENTIFIER) && current().value() != "_" &&
                 peek().type() == TOKEN_LBRACE);
            if (check(TOKEN_IDENTIFIER) && current().value() == "_") {
                advance();
                arm.pattern = nullptr;
                has_wildcard = true;
            } else if (enum_pattern_ahead()) {
                std::string en, member;
                bool irrefutable = false;
                arm.pattern = parse_enum_pattern(parse_pattern, &en, &member, &irrefutable);
                if (check(TOKEN_PIPE))
                    error(tulpar::i18n::tr_en(
                        "veri tasiyan enum deseninde `|` henuz yok; her uye icin ayri kol yaz",
                        "`|` is not supported between data-carrying enum patterns yet; write "
                        "one arm per member"));
                if (!match_enum.empty() && match_enum != en)
                    error("'" + match_enum + "' / '" + en + "'" +
                          tulpar::i18n::tr_en(": bir match iki ayri enum'un desenlerini karistiramaz",
                                              ": a match cannot mix patterns of two enums"));
                match_enum = en;
                if (std::find(covered.begin(), covered.end(), member) != covered.end())
                    error("'" + en + "." + member + "'" +
                          tulpar::i18n::tr_en(" kolu ulasilamaz: onceki bir kol hepsini karsiliyor",
                                              " arm is unreachable: an earlier arm covers it"));
                if (irrefutable) covered.push_back(member);
            } else if (is_destructure) {
                has_other = true;
                // Array / struct / object destructuring pattern (no `|`).
                arm.pattern = parse_pattern();
            } else {
                has_other = true;
                std::vector<std::unique_ptr<ASTNode>> atoms;
                do {
                    SourceLocation aloc(current().line(), current().column());
                    // TABAN kPrecBitOr: `|` artik AYNI ZAMANDA bit VEYA
                    // isleci (tek token, TOKEN_PIPE). Tabani vermeseydik
                    // `1 | 2 => ...` deseni tek bir `1|2` ifadesine (=3)
                    // cokerdi ve match kolu SESSIZCE anlam degistirirdi —
                    // kaynak hala derlenirdi, yalniz yanlis esleserdi.
                    // Oncelik dongusu `op_prec <= precedence` ile kirildigi
                    // icin `|`(=kPrecBitOr) burada durur, daha SIKI baglayan
                    // her sey (`^`, `&`, `+`, ...) desende calismaya devam eder.
                    auto atom = parse_expression(kPrecBitOr);
                    if (check(TOKEN_DOTDOT)) {
                        advance();
                        auto hi = parse_expression(kPrecBitOr);
                        atom = std::make_unique<ASTNode>(
                            BinaryOp(std::move(atom), std::move(hi), TOKEN_DOTDOT, aloc));
                    }
                    atoms.push_back(std::move(atom));
                } while (match(TOKEN_PIPE));
                if (atoms.size() == 1) {
                    arm.pattern = std::move(atoms[0]);
                } else {
                    arm.pattern = std::make_unique<ASTNode>(Block(std::move(atoms), loc));
                }
            }
            expect(TOKEN_FAT_ARROW, "Expected '=>' in match arm");
            if (check(TOKEN_LBRACE)) {
                arm.body = parse_block();
            } else {
                arm.body = parse_expression();
            }
            arms.push_back(std::move(arm));
            match(TOKEN_COMMA); // optional separator/trailing comma
        }
        expect(TOKEN_RBRACE, "Expected '}' to close match");
        if (!match_enum.empty()) {
            const std::string at = " at line " + std::to_string(loc.line);
            if (has_other)
                error("'" + match_enum + "'" +
                      tulpar::i18n::tr_en(" match'inde yalniz bu enum'un desenleri ve `_` olabilir",
                                          " match: only patterns of this enum and `_` are allowed") +
                      at);
            std::string missing;
            for (const auto& m : data_enum(match_enum)->members)
                if (std::find(covered.begin(), covered.end(), m.first) == covered.end())
                    missing += (missing.empty() ? "" : ", ") + m.first;
            if (!missing.empty() && !has_wildcard)
                error(std::string(tulpar::i18n::tr_en("match eksik: '", "match is not exhaustive: '")) +
                      match_enum + "'" +
                      tulpar::i18n::tr_en(" uyeleri karsilanmiyor: ", " members not covered: ") +
                      missing +
                      tulpar::i18n::tr_en(" (kol ya da `_ =>` ekle)", " (add an arm or `_ =>`)") + at);
        }
        return std::make_unique<ASTNode>(MatchExpr(std::move(subject), std::move(arms), loc));
    }

    // Literals
    if (check(TOKEN_INT_LITERAL)) {
        // stoll raises out_of_range/invalid_argument; catch instead of crashing.
        // Literals that overflow i64 (e.g. BigInt: 123...890) are clamped to
        // INT64_MAX with a warning; runtime BigInt support is the proper fix.
        long long value = 0;
        const std::string& tok = current().value();
        try {
            value = std::stoll(tok);
        } catch (const std::out_of_range&) {
            if (tulpar::diag_sink_active()) {
                if (!g_parser_quiet)
                    tulpar::diag_sink_push(current().line(), 1, 0, "warning",
                        tulpar::i18n::tr_en("sayi i64 araligi disinda; INT64_MAX'a kirpildi",
                                            "integer literal does not fit in i64; clamped to INT64_MAX"),
                        nullptr);
            } else
            std::fprintf(stderr,
                "Uyari (Satir %d): '%s' i64 aralik disinda; INT64_MAX'a kirpildi.\n",
                current().line(), tok.c_str());
            value = INT64_MAX;
        } catch (const std::invalid_argument&) {
            error("Invalid integer literal");
        }
        advance();
        return std::make_unique<ASTNode>(IntLiteral(value, loc));
    }

    if (check(TOKEN_FLOAT_LITERAL)) {
        // strtod, std::stod DEGIL (2026-10-02): stod sonuc ERANGE oldugunda
        // out_of_range atiyor ve buradaki yakalayici 0.0 yaziyordu — yani
        // `1e400` (tasma) SIFIR, `5e-324` (alt normal, gecerli bir double)
        // SIFIR oluyordu. Sessiz yanlis deger: `print(1e400)` "0" basiyordu.
        // strtod ayni sayiyi dogru yuvarlanmis dondurur: tasmada inf (C,
        // Python, JS'nin `1e400`u), alt normalde en yakin alt normal.
        double value = 0.0;
        {
            const std::string &lit = current().value();
            char *end = nullptr;
            value = std::strtod(lit.c_str(), &end);
            if (end == lit.c_str()) error("Invalid float literal");
        }
        advance();
        return std::make_unique<ASTNode>(FloatLiteral(value, loc));
    }
    
    if (check(TOKEN_STRING_LITERAL)) {
        std::string value = current().value();
        advance();
        return std::make_unique<ASTNode>(StringLiteral(value, loc));
    }

    if (check(TOKEN_TSTRING_LITERAL)) {
        std::string tmpl = current().value();
        advance();
        return build_tstring(tmpl, loc);
    }
    
    if (check(TOKEN_TRUE)) {
        advance();
        return std::make_unique<ASTNode>(BoolLiteral(true, loc));
    }
    
    if (check(TOKEN_FALSE)) {
        advance();
        return std::make_unique<ASTNode>(BoolLiteral(false, loc));
    }

    if (check(TOKEN_NULL)) {
        advance();
        return std::make_unique<ASTNode>(NullLiteral(loc));
    }

    // Array literal
    if (check(TOKEN_LBRACKET)) {
        return parse_array_literal();
    }
    
    // Object literal
    if (check(TOKEN_LBRACE)) {
        return parse_object_literal();
    }
    
    // Identifier
    if (check(TOKEN_IDENTIFIER)) {
        std::string name = current().value();
        advance();
        return std::make_unique<ASTNode>(Identifier(name, loc));
    }
    
    // Lambda head check. `(<type-keyword> ...)  =>  body` is a
    // lambda expression. Tulpar doesn't have C-style casts, so a
    // `(` followed by a type keyword in expression position is
    // unambiguously a lambda head — never a parenthesised
    // expression. Codegen / first-class function values aren't
    // wired up yet, so we surface a clear "not yet supported"
    // diagnostic here instead of letting it fall through to the
    // generic "Unexpected token in expression" message. The
    // TOKEN_FAT_ARROW token landed alongside this scaffolding so
    // a future Plan 06 PR can drop in the parser + codegen for
    // real without touching the lexer.
    if (check(TOKEN_LPAREN)) {
        int paren_nesting = 0;
        size_t scan_pos = position_;
        bool is_lambda = false;
        while (scan_pos < tokens_.size() && tokens_[scan_pos].type() != TOKEN_EOF) {
            if (tokens_[scan_pos].type() == TOKEN_LPAREN) {
                paren_nesting++;
            } else if (tokens_[scan_pos].type() == TOKEN_RPAREN) {
                paren_nesting--;
                if (paren_nesting == 0) {
                    if (scan_pos + 1 < tokens_.size() && tokens_[scan_pos + 1].type() == TOKEN_FAT_ARROW) {
                        is_lambda = true;
                    }
                    break;
                }
            }
            scan_pos++;
        }
        if (is_lambda) {
            SourceLocation lam_loc(current().line(), current().column());
            advance(); // consume '('
            std::vector<Parameter> parameters;
            if (!check(TOKEN_RPAREN)) {
                do {
                    bool untyped = check(TOKEN_IDENTIFIER) &&
                                   (peek(1).type() == TOKEN_COMMA ||
                                    peek(1).type() == TOKEN_ASSIGN ||
                                    peek(1).type() == TOKEN_RPAREN);
                    if (untyped) {
                        Token param_name = current();
                        advance();
                        parameters.emplace_back(param_name.value(), TYPE_UNKNOWN);
                    } else {
                        std::optional<std::string> param_custom_type;
                        if (check(TOKEN_IDENTIFIER)) {
                            param_custom_type = current().value();
                        }
                        DataType param_type = parse_type();
                        if (last_type_qualified_ && param_type == TYPE_CUSTOM) param_custom_type = last_type_custom_name_;  // K013
                        if (param_type != TYPE_CUSTOM) param_custom_type.reset();
                        Token param_name = expect(TOKEN_IDENTIFIER, "Expected parameter name");
                        Parameter par(param_name.value(), param_type);
                        par.custom_type = std::move(param_custom_type);
                        par.enum_type = last_type_enum_name_;   // K027
                        par.row_type = last_type_row_;
                        par.elem_custom_type = is_array_type(param_type) ? last_type_custom_name_ : std::nullopt;  // `Dusman[] d` (P1.1)
                        parameters.push_back(std::move(par));
                    }
                    if (check(TOKEN_ASSIGN))
                        error(std::string(tulpar::i18n::tr_en(
                                  "lambda parametresi varsayilan deger alamaz (`func` kullanin)",
                                  "a lambda parameter cannot have a default value (use a `func`)")) +
                              " at line " + std::to_string(current().line()));
                } while (match(TOKEN_COMMA));
            }
            expect(TOKEN_RPAREN, "Expected ')' after lambda parameters");
            expect(TOKEN_FAT_ARROW, "Expected '=>' after lambda parameters");
            std::unique_ptr<ASTNode> body;
            {
                // Lambda govdesi cevreleyen fonksiyonun tuple donusunu
                // GORMEZ: icindeki `return a, b;` hata olmali.
                struct NoTupleGuard {
                    Parser* p;
                    std::vector<TupleElem> saved;
                    explicit NoTupleGuard(Parser* pp)
                        : p(pp), saved(std::move(pp->current_tuple_types_)) {
                        p->current_tuple_types_.clear();
                    }
                    ~NoTupleGuard() { p->current_tuple_types_ = std::move(saved); }
                } no_tuple(this);
                if (check(TOKEN_LBRACE)) {
                    body = parse_block();
                } else {
                    body = parse_expression();
                }
            }
            return std::make_unique<ASTNode>(LambdaExpr(std::move(parameters), std::move(body), lam_loc));
        }
    }

    // Parenthesized expression
    if (match(TOKEN_LPAREN)) {
        auto expr = parse_expression();
        expect(TOKEN_RPAREN, "Expected ')' after expression");
        return expr;
    }

    if (check(TOKEN_FAT_ARROW)) {
        error("'=>' outside a lambda head");
        return nullptr;
    }

    error("Unexpected token in expression");
    return nullptr;
}

std::unique_ptr<ASTNode> Parser::parse_postfix(std::unique_ptr<ASTNode> expr) {
    while (true) {
        // Acik jenerik tip argumani: `ilk<int>(xs)`. Yalniz on taramada jenerik
        // bilinen fonksiyon adinda ve `<tipler>(` bicimi tam tutuyorsa — yoksa
        // `a < b` karsilastirmasi aynen kalir.
        if (check(TOKEN_LESS)) {
            auto* gid = std::get_if<Identifier>(&expr->value);
            if (gid && generic_funcs_.count(gid->name) && generic_call_ahead()) {
                const std::string fname = gid->name;
                const int tline = current().line();
                advance();  // '<'
                std::vector<DataType> targs;
                do { targs.push_back(parse_type()); } while (match(TOKEN_COMMA));
                expect(TOKEN_GREATER, "Expected '>' after type arguments");
                expect(TOKEN_LPAREN, "Expected '(' after type arguments");
                if (targs.size() != generic_funcs_[fname])
                    report_soft_parse_error(
                        tline,
                        std::string(tulpar::i18n::tr_en("jenerik fonksiyon '", "generic function '")) +
                            fname + tulpar::i18n::tr_en("' tip argumani sayisi yanlis",
                                                        "' has the wrong number of type arguments"),
                        fname.c_str(), nullptr);
                expr = parse_call(std::move(expr));
                if (auto* fc = std::get_if<FunctionCall>(&expr->value)) fc->type_args = std::move(targs);
                continue;
            }
        }
        if (match(TOKEN_LPAREN)) {
            expr = parse_call(std::move(expr));
        } else if (match(TOKEN_LBRACKET)) {
            expr = parse_array_access(std::move(expr));
        } else if (match(TOKEN_DOT)) {
            SourceLocation dot_loc(current().line(), current().column());
            // Field name is normally an identifier, but reserved type keywords
            // are also allowed here so `req.json`, `obj.type`, etc. desugar to
            // `req["json"]` / `obj["type"]` — handy since `json` is a keyword.
            Token field = current();
            TulparTokenType ft = field.type();
            if (ft == TOKEN_IDENTIFIER || ft == TOKEN_JSON_TYPE ||
                ft == TOKEN_INT_TYPE || ft == TOKEN_FLOAT_TYPE ||
                ft == TOKEN_STR_TYPE || ft == TOKEN_BOOL_TYPE ||
                ft == TOKEN_ARRAY_TYPE || ft == TOKEN_TYPE_KW) {
                advance();
            } else {
                field = expect(TOKEN_IDENTIFIER, "Expected field name after '.'");
            }

            // ENUM UYESI (P0.2): `Ekran.MENU` -> IntLiteral. Nitelikli
            // cagridan ONCE bakilir; `Ekran.MENU(...)` bir literal cagrisi
            // olarak dogal yoldan reddedilir. Bilinmeyen uye burada, ad ve
            // satirla birlikte hata (`Ekran.MENUU` sessizce `Ekran["MENUU"]`
            // olup calisma zamaninda 0 dondurmesin diye).
            if (const auto* head = std::get_if<Identifier>(&expr->value)) {
                if (const EnumInfo* de = data_enum(head->name)) {
                    const std::string ename = head->name;
                    expr = parse_enum_constructor(ename, *de, field, dot_loc);
                    continue;
                }
                if (is_enum_name(head->name)) {
                    const long long* v = enum_member_value(head->name, field.value());
                    if (!v) {
                        error("'" + head->name + "' sayiminda '" + field.value() +
                              "' adli uye yok / enum '" + head->name +
                              "' has no member '" + field.value() + "'");
                    }
                    IntLiteral lit(*v, dot_loc);
                    lit.enum_name = head->name;   // K027: nominal denetim + match tamligi
                    expr = std::make_unique<ASTNode>(std::move(lit));
                    continue;
                }
            }

            // Qualified call: `<head>.<name>(args)` parses as a single
            // FunctionCall whose `name` is the unmangled member identifier
            // and whose `receiver` field holds the head expression. Codegen
            // (AOT + VM) is what picks the actual dispatch:
            //
            //   1. If `<head_name>__<name>` resolves as a function (i.e. the
            //      head is a `import "..." as <head>` alias), call it as
            //      a module-alias call (current behavior, unchanged).
            //   2. Otherwise, call `<name>` with `<head>` prepended to the
            //      argument list — Python/Go-style method dispatch on a
            //      regular variable / json / struct.
            //   3. Otherwise, "function not found" with the raw method
            //      name.
            //
            // Trigger fires whenever the next token is `(`, for ANY head
            // expression — a bare identifier (`r.area()`), an array element
            // (`ents[i].area()`), or a call result (`mk(3,5).area()`). The
            // resolver decides: an identifier head may be a module alias
            // (`<head>__<name>`); everything else can only be method dispatch
            // (`<name>(<head>, args...)`), since a non-identifier head can
            // never name an import alias. Field access (`p.x`, no parens)
            // keeps falling through to the ArrayAccess desugar below.
            if (check(TOKEN_LPAREN)) {
                std::string method_name = field.value();
                auto receiver_node = std::move(expr);
                advance(); // consume '('
                std::vector<std::unique_ptr<ASTNode>> arguments;
                if (!check(TOKEN_RPAREN)) {
                    do {
                        arguments.push_back(parse_expression());
                    } while (match(TOKEN_COMMA));
                }
                expect(TOKEN_RPAREN, "Expected ')' after arguments");
                FunctionCall fc(method_name, std::move(arguments), dot_loc);
                fc.receiver = std::move(receiver_node);
                expr = std::make_unique<ASTNode>(std::move(fc));
                continue;
            }

            // Member access: obj.field  -->  obj["field"]
            // Desugars to ArrayAccess with a string literal index, so the
            // existing object-store/load runtime path handles it as-is.
            auto key = std::make_unique<ASTNode>(
                StringLiteral(field.value(), dot_loc)
            );
            expr = std::make_unique<ASTNode>(
                ArrayAccess(std::move(expr), std::move(key), dot_loc)
            );
        } else if (match(TOKEN_PLUS_PLUS)) {
            // x++ becomes increment
            SourceLocation loc(current().line(), current().column());
            if (auto* id = std::get_if<Identifier>(&expr->value)) {
                // G5: `x++` de bir YAZMA. Yalniz `x = ...` denetlenseydi
                // const bir degisken `++` ile sessizce degistirilebilirdi.
                if (name_is_const(id->name))
                    reject_const_write(Token(TOKEN_IDENTIFIER, id->name,
                                             loc.line, loc.column));
                return std::make_unique<ASTNode>(IncrementOp(id->name, loc));
            }
            // `a[0]++` / `j["n"]++`: hedefi TASI. Eskiden buraya dusuldugunde
            // `++` zaten tuketilmis oluyor ve hicbir sey yapilmiyordu —
            // program derleniyor, calisiyor, deger degismiyordu.
            return std::make_unique<ASTNode>(IncrementOp(std::move(expr), loc));
        } else if (match(TOKEN_MINUS_MINUS)) {
            // x-- becomes decrement
            SourceLocation loc(current().line(), current().column());
            if (auto* id = std::get_if<Identifier>(&expr->value)) {
                if (name_is_const(id->name))
                    reject_const_write(Token(TOKEN_IDENTIFIER, id->name,
                                             loc.line, loc.column));
                return std::make_unique<ASTNode>(DecrementOp(id->name, loc));
            }
            return std::make_unique<ASTNode>(DecrementOp(std::move(expr), loc));
        } else {
            break;
        }
    }
    return expr;
}

std::unique_ptr<ASTNode> Parser::parse_call(std::unique_ptr<ASTNode> callee) {
    SourceLocation loc(current().line(), current().column());
    
    // Parse arguments
    std::vector<std::unique_ptr<ASTNode>> arguments;
    
    if (!check(TOKEN_RPAREN)) {
        do {
            arguments.push_back(parse_expression());
        } while (match(TOKEN_COMMA));
    }
    
    expect(TOKEN_RPAREN, "Expected ')' after arguments");
    
    if (auto* id = std::get_if<Identifier>(&callee->value)) {
        return std::make_unique<ASTNode>(
            FunctionCall(id->name, std::move(arguments), loc)
        );
    } else {
        return std::make_unique<ASTNode>(
            FunctionCall(std::move(callee), std::move(arguments), loc)
        );
    }
}

std::unique_ptr<ASTNode> Parser::parse_array_access(std::unique_ptr<ASTNode> object) {
    SourceLocation loc(current().line(), current().column());
    auto index = parse_expression();
    expect(TOKEN_RBRACKET, "Expected ']' after array index");
    
    return std::make_unique<ASTNode>(
        ArrayAccess(std::move(object), std::move(index), loc)
    );
}

std::unique_ptr<ASTNode> Parser::parse_array_literal() {
    SourceLocation loc(current().line(), current().column());
    advance(); // consume '['
    
    std::vector<std::unique_ptr<ASTNode>> elements;
    
    if (!check(TOKEN_RBRACKET)) {
        do {
            elements.push_back(parse_expression());
        } while (match(TOKEN_COMMA));
    }
    
    expect(TOKEN_RBRACKET, "Expected ']' after array elements");
    
    return std::make_unique<ASTNode>(ArrayLiteral(std::move(elements), loc));
}

std::unique_ptr<ASTNode> Parser::parse_object_literal() {
    // Generic object literal at expression position. Originally only string
    // keys (`{"x": 1}`) were accepted; PR4 added bare-identifier keys for
    // typed-struct VAR_DECL init (`Point p = { x: 1 }`). PR5 promotes that
    // relaxation to the generic path so struct literals also work in
    // function-argument position (`volume({ w: 2, h: 3 })`) and other
    // expression contexts. Object literals only appear at expression
    // position — `{` at statement position routes through parse_block —
    // so widening the key set doesn't introduce new ambiguity with blocks.
    SourceLocation loc(current().line(), current().column());
    advance(); // consume '{'

    std::vector<std::pair<std::string, std::unique_ptr<ASTNode>>> fields;

    if (!check(TOKEN_RBRACE)) {
        do {
            std::string key;
            if (check(TOKEN_STRING_LITERAL) || check(TOKEN_IDENTIFIER)) {
                key = current().value();
                advance();
            } else {
                error("Expected string or identifier key in object");
            }
            expect(TOKEN_COLON, "Expected ':' after object key");
            auto value = parse_expression();

            fields.emplace_back(std::move(key), std::move(value));
        } while (match(TOKEN_COMMA));
    }

    expect(TOKEN_RBRACE, "Expected '}' after object fields");

    return std::make_unique<ASTNode>(ObjectLiteral(std::move(fields), loc));
}

std::unique_ptr<ASTNode> Parser::parse_struct_literal_init() {
    SourceLocation loc(current().line(), current().column());
    advance(); // consume '{'

    std::vector<std::pair<std::string, std::unique_ptr<ASTNode>>> fields;

    if (!check(TOKEN_RBRACE)) {
        do {
            std::string key;
            if (check(TOKEN_STRING_LITERAL) || check(TOKEN_IDENTIFIER)) {
                key = current().value();
                advance();
            } else {
                error("Expected field name in struct literal");
            }
            expect(TOKEN_COLON, "Expected ':' after struct field name");
            auto value = parse_expression();

            fields.emplace_back(std::move(key), std::move(value));
        } while (match(TOKEN_COMMA));
    }

    expect(TOKEN_RBRACE, "Expected '}' after struct fields");

    return std::make_unique<ASTNode>(ObjectLiteral(std::move(fields), loc));
}

// ============================================================================
// Type Parsing
// ============================================================================

// `float[]`, `int[]`, `str[]`, `bool[]`, `json[]` — köşeli ayraç biçimi.
//
// Tipli diziler dilde zaten VARDI (`arrayFloat` / `diziOndalık`), eksik olan
// yalnız bu yazımdı; `float[] x = []` ayrıştırma hatası veriyordu ve bu, C /
// Java / Go / TypeScript'ten gelen herkesin ilk deneyeceği biçim. Aynı tipin
// iki yazımı olması TR+EN ikiz adlandırmayla da tutarlı.
//
// Ayraçlar taban tipten SONRA tüketiliyor, yani `[` görülmezse taban tip
// olduğu gibi dönüyor ve mevcut hiçbir bildirim etkilenmiyor.
static DataType array_of(DataType base) {
    switch (base) {
    case TYPE_INT: return TYPE_ARRAY_INT;
    case TYPE_FLOAT: return TYPE_ARRAY_FLOAT;
    case TYPE_STRING: return TYPE_ARRAY_STR;
    case TYPE_BOOL: return TYPE_ARRAY_BOOL;
    case TYPE_JSON: return TYPE_ARRAY_JSON;
    // Elemanı tipli olmayan her şey (kullanıcı struct'ı, `var`, dizinin
    // dizisi) düz `array`: motor bunları zaten kutulu tutuyor ve yanlış bir
    // eleman tipi uydurmaktansa tipsiz kalmak doğru.
    default: return TYPE_ARRAY;
    }
}

// ---- coklu donus / tuple (P0.1, 2026-09-21) --------------------------------
// Bkz. parser.hpp'deki tuple notu.

static bool is_type_keyword_token(TulparTokenType t) {
    switch (t) {
        case TOKEN_INT_TYPE: case TOKEN_FLOAT_TYPE: case TOKEN_STR_TYPE:
        case TOKEN_BOOL_TYPE: case TOKEN_ARRAY_TYPE: case TOKEN_ARRAY_INT:
        case TOKEN_ARRAY_FLOAT: case TOKEN_ARRAY_STR: case TOKEN_ARRAY_BOOL:
        case TOKEN_ARRAY_JSON: case TOKEN_JSON_TYPE: case TOKEN_VAR:
            return true;
        default:
            return false;
    }
}

// Tuple eleman tipinin ad etiketi — sentezlenen struct adi bundan uretilir
// (`__tup_float_float`). Ayni tip listesi her yerde ayni ada cozulur; bu,
// modul sinirinda da tutar (register_struct_type ayni adi bir kez kaydeder).
static std::string tuple_type_tag(DataType t, const std::optional<std::string>& custom) {
    switch (t) {
        case TYPE_INT: return "int";
        case TYPE_FLOAT: return "float";
        case TYPE_STRING: return "str";
        case TYPE_BOOL: return "bool";
        case TYPE_JSON: return "json";
        case TYPE_ARRAY: return "array";
        case TYPE_ARRAY_INT: return "arrayInt";
        case TYPE_ARRAY_FLOAT: return "arrayFloat";
        case TYPE_ARRAY_STR: return "arrayStr";
        case TYPE_ARRAY_BOOL: return "arrayBool";
        case TYPE_ARRAY_JSON: return "arrayJson";
        case TYPE_CUSTOM: return custom.value_or("custom");
        default: return "var";
    }
}

static DataType tuple_array_of(DataType t) {
    switch (t) {
        case TYPE_INT: return TYPE_ARRAY_INT;
        case TYPE_FLOAT: return TYPE_ARRAY_FLOAT;
        case TYPE_STRING: return TYPE_ARRAY_STR;
        case TYPE_BOOL: return TYPE_ARRAY_BOOL;
        case TYPE_JSON: return TYPE_ARRAY_JSON;
        default: return TYPE_ARRAY;
    }
}

// `func AD ( ... ) : ( T, T )` kaliplarinin HAM listesi (tanimlayicilar
// cozulmeden). Hem yerel on tarama hem import onbellegi kullanir (K030).
std::vector<Parser::RawTupleSig> Parser::scan_tuple_sigs_raw(const std::vector<Token>& toks) {
    std::vector<RawTupleSig> out;
    const size_t n = toks.size();
    for (size_t i = 0; i + 3 < n; i++) {
        if (toks[i].type() != TOKEN_FUNC ||
            toks[i + 1].type() != TOKEN_IDENTIFIER ||
            toks[i + 2].type() != TOKEN_LPAREN) continue;
        const std::string& fname = toks[i + 1].value();
        // parametre listesini atla (eslesen parantez)
        size_t j = i + 3;
        int depth = 1;
        while (j < n && depth > 0) {
            if (toks[j].type() == TOKEN_LPAREN) depth++;
            else if (toks[j].type() == TOKEN_RPAREN) depth--;
            j++;
        }
        if (depth != 0) continue;
        if (j < n && toks[j].type() == TOKEN_COLON) j++;
        if (j >= n || toks[j].type() != TOKEN_LPAREN) continue;
        j++;
        std::vector<RawTupleElem> elems;
        bool ok = true;
        while (j < n && toks[j].type() != TOKEN_RPAREN) {
            RawTupleElem e;
            const Token& t = toks[j];
            switch (t.type()) {
                case TOKEN_INT_TYPE: e.base = TYPE_INT; break;
                case TOKEN_FLOAT_TYPE: e.base = TYPE_FLOAT; break;
                case TOKEN_STR_TYPE: e.base = TYPE_STRING; break;
                case TOKEN_BOOL_TYPE: e.base = TYPE_BOOL; break;
                case TOKEN_JSON_TYPE: e.base = TYPE_JSON; break;
                case TOKEN_ARRAY_TYPE: e.base = TYPE_ARRAY; break;
                case TOKEN_ARRAY_INT: e.base = TYPE_ARRAY_INT; break;
                case TOKEN_ARRAY_FLOAT: e.base = TYPE_ARRAY_FLOAT; break;
                case TOKEN_ARRAY_STR: e.base = TYPE_ARRAY_STR; break;
                case TOKEN_ARRAY_BOOL: e.base = TYPE_ARRAY_BOOL; break;
                case TOKEN_ARRAY_JSON: e.base = TYPE_ARRAY_JSON; break;
                case TOKEN_IDENTIFIER: e.base = TYPE_CUSTOM; e.ident = t.value(); break;
                default: ok = false; break;
            }
            if (!ok) break;
            j++;
            while (j + 1 < n && toks[j].type() == TOKEN_LBRACKET &&
                   toks[j + 1].type() == TOKEN_RBRACKET) {
                e.arrays++;
                j += 2;
            }
            elems.push_back(std::move(e));
            if (j < n && toks[j].type() == TOKEN_COMMA) j++;
        }
        if (!ok || elems.size() < 2) continue;
        out.emplace_back(fname, std::move(elems));
    }
    return out;
}

// Ham elemanlari cozer: tanimlayici bir enum ise int, degilse struct adi;
// her `[]` soneki dizi tipine cevirir (eski prescan_tuple_sigs ile ayni kural).
std::vector<Parser::TupleElem> Parser::resolve_tuple_elems(
        const std::vector<RawTupleElem>& raw) const {
    std::vector<TupleElem> out;
    out.reserve(raw.size());
    for (const auto& r : raw) {
        TupleElem e;
        if (r.base == TYPE_CUSTOM) {
            if (is_enum_name(r.ident)) { e.type = TYPE_INT; e.enum_name = r.ident; }
            else { e.type = TYPE_CUSTOM; e.custom = r.ident; }
        } else {
            e.type = r.base;
        }
        for (int k = 0; k < r.arrays; k++) {
            e.type = tuple_array_of(e.type);
            e.custom.reset();
        }
        if (e.type != TYPE_INT && e.type != TYPE_ARRAY_INT) e.enum_name.reset();
        out.push_back(std::move(e));
    }
    return out;
}

std::unordered_map<std::string, std::vector<Parser::TupleElem>> Parser::program_tuple_sigs_;
bool Parser::capture_program_sigs_ = false;

void Parser::begin_program() {
    program_tuple_sigs_.clear();
    capture_program_sigs_ = true;
}

void tulpar_parser_begin_program() { Parser::begin_program(); }

void Parser::prescan_tuple_sigs() {
    for (auto& sig : scan_tuple_sigs_raw(tokens_))
        tuple_sigs_[sig.first] = resolve_tuple_elems(sig.second);
    // Import edilen modullerin imzalari (K030): yerel ad kazanir.
    for (const auto& sig : imported_tuple_sigs_raw_)
        if (!tuple_sigs_.count(sig.first)) tuple_sigs_[sig.first] = resolve_tuple_elems(sig.second);
    // Programin tablosu (oyun geri bildirimi #7). Kok ayristirma yakalar
    // (kendi + butun import agaci = programin her `: (T, T)` fonksiyonu);
    // modul ayristirmalari onu EN SON, yalniz kendi bilmedigi adlar icin
    // ekler. Eskiden modul yalniz KENDI import'larini gorebiliyordu: kok
    // dosyanin ya da kardes modulun fonksiyonuna normal cagri derleniyor,
    // `float a, b = f();` "dogrudan cagrisi olmali" diye reddediliyordu.
    // Gorunurluk karari kodgende (oyun geri bildirimi #5): sonra ice
    // aktarilan kardesin fonksiyonu burada kabul edilir ama kodgen
    // normal cagridaki ipuculu "bulunamadi" hatasini verir.
    if (capture_program_sigs_) {
        program_tuple_sigs_ = tuple_sigs_;
        capture_program_sigs_ = false;
    } else {
        for (const auto& kv : program_tuple_sigs_)
            if (!tuple_sigs_.count(kv.first)) tuple_sigs_[kv.first] = kv.second;
    }
}

// '(' T, T, ... ')' — en az iki tip. `(` tuketilmemis gelir.
std::vector<Parser::TupleElem> Parser::parse_tuple_type_list() {
    expect(TOKEN_LPAREN, "Expected '('");
    std::vector<TupleElem> elems;
    do {
        TupleElem e;
        std::optional<std::string> cn;
        if (check(TOKEN_IDENTIFIER)) cn = current().value();
        e.type = parse_type();
        if (e.type == TYPE_CUSTOM) e.custom = cn;
        e.enum_name = last_type_enum_name_;
        elems.push_back(std::move(e));
    } while (match(TOKEN_COMMA));
    expect(TOKEN_RPAREN, "coklu donus tip listesinden sonra ')' bekleniyordu / "
                         "Expected ')' after tuple return types");
    if (elems.size() < 2) {
        error("coklu donus en az iki tip ister: `(float, float)` / "
              "a tuple return type needs at least two types");
    }
    return elems;
}

std::string Parser::tuple_struct_name(const std::vector<TupleElem>& elems) {
    std::string name = "__tup";
    for (const auto& e : elems) name += "_" + tuple_type_tag(e.type, e.custom);
    if (!synth_tuple_structs_.count(name)) synth_tuple_structs_[name] = elems;
    return name;
}

// `f(...)` dogrudan adlandirilmis cagri ve f on taramada tuple bildirdiyse
// imzasi; yoksa nullptr.
const std::vector<Parser::TupleElem>* Parser::tuple_sig_of_call(const ASTNode* call) const {
    if (!call) return nullptr;
    const auto* fc = std::get_if<FunctionCall>(&call->value);
    if (!fc || fc->name.empty() || fc->callee) return nullptr;
    if (fc->receiver) {
        // `g.bol(...)` — `import "m" as g` ile gelen modul fonksiyonu (K030).
        const auto* rid = std::get_if<Identifier>(&fc->receiver->value);
        if (!rid) return nullptr;
        auto it = tuple_sigs_.find(rid->name + "__" + fc->name);
        return it == tuple_sigs_.end() ? nullptr : &it->second;
    }
    auto it = tuple_sigs_.find(fc->name);
    return it == tuple_sigs_.end() ? nullptr : &it->second;
}

std::unique_ptr<ASTNode> Parser::make_tuple_temp_decl(const std::string& tmp,
                                                      const std::string& struct_name,
                                                      std::unique_ptr<ASTNode> init,
                                                      SourceLocation loc) {
    VariableDecl vd(tmp, TYPE_CUSTOM, std::move(init), loc);
    vd.custom_type = struct_name;
    scope_declare(tmp, false);
    return std::make_unique<ASTNode>(std::move(vd));
}

// `__t._i` — ayristiricinin `.` sekeriyle AYNI dugum (ArrayAccess + str).
std::unique_ptr<ASTNode> Parser::make_tuple_field(const std::string& var, size_t idx,
                                                  SourceLocation loc) {
    auto obj = std::make_unique<ASTNode>(Identifier(var, loc));
    auto key = std::make_unique<ASTNode>(StringLiteral("_" + std::to_string(idx), loc));
    return std::make_unique<ASTNode>(ArrayAccess(std::move(obj), std::move(key), loc));
}

// `float dx, dz = f(...);`  (ilk ad ve tipi cagiran okudu; imlec `,`de)
//   -> __tN = f(...);  [pending] float dx = __tN._0; float dz = __tN._1;
std::unique_ptr<ASTNode> Parser::parse_tuple_var_decl(SourceLocation loc,
                                                      DataType first_type,
                                                      std::optional<std::string> first_custom,
                                                      std::optional<std::string> first_enum,
                                                      const std::string& first_name,
                                                      bool is_const) {
    struct Bind {
        std::string name;
        DataType type;
        std::optional<std::string> custom;
        std::optional<std::string> enum_name;
    };
    std::vector<Bind> binds;
    binds.push_back({first_name, first_type, first_custom, first_enum});
    while (match(TOKEN_COMMA)) {
        DataType t = first_type;               // tip yazilmazsa ilkininki
        std::optional<std::string> c = first_custom;
        std::optional<std::string> en = first_enum;
        const bool has_type = is_type_keyword_token(current().type()) ||
                              (check(TOKEN_IDENTIFIER) && peek().type() == TOKEN_IDENTIFIER);
        if (has_type) {
            std::optional<std::string> cn;
            if (check(TOKEN_IDENTIFIER)) cn = current().value();
            t = parse_type();
            c = (t == TYPE_CUSTOM) ? cn : std::nullopt;
            en = last_type_enum_name_;
        }
        Token nt = expect(TOKEN_IDENTIFIER, "Expected variable name");
        binds.push_back({nt.value(), t, c, en});
    }
    expect(TOKEN_ASSIGN, "coklu bildirim baslatici ister: `float a, b = f();` / "
                         "tuple declaration requires an initialiser");
    auto init = parse_expression();
    expect(TOKEN_SEMICOLON, "Expected ';' after variable declaration");
    const std::vector<TupleElem>* sig = tuple_sig_of_call(init.get());
    if (!sig) {
        // Konum BILDIRIMIN satiri: `;` tuketildikten sonra imlec bir sonraki
        // satirda (hata eskiden bir satir kayik basiliyordu, K030).
        error("coklu bildirimin sag tarafi `: (T, T)` bildiren bir fonksiyonun "
              "(bu dosyada ya da ice aktarilan modulde) dogrudan cagrisi olmali / "
              "the right-hand side of a tuple declaration must directly call a "
              "function declared with `: (T, T)` (here or in an imported module)"
              " at line " + std::to_string(loc.line));
    }
    if (sig->size() != binds.size()) {
        error(std::to_string(binds.size()) + " ad, " + std::to_string(sig->size()) +
              " deger: coklu bildirim fonksiyonun tip sayisiyla eslesmeli / " +
              std::to_string(binds.size()) + " names but the function returns " +
              std::to_string(sig->size()) + " values at line " + std::to_string(loc.line));
    }
    const std::string sname = tuple_struct_name(*sig);
    const std::string tmp = "__t" + std::to_string(tuple_tmp_counter_++);
    auto tmp_decl = make_tuple_temp_decl(tmp, sname, std::move(init), loc);
    for (size_t i = 0; i < binds.size(); i++) {
        DataType t = binds[i].type;
        std::optional<std::string> c = binds[i].custom;
        std::optional<std::string> en = binds[i].enum_name;
        if (t == TYPE_UNKNOWN) {  // `var a, b`
            t = (*sig)[i].type;
            c = (*sig)[i].custom;
            en = (*sig)[i].enum_name;
        }
        VariableDecl vd(binds[i].name, t, make_tuple_field(tmp, i, loc), loc);
        vd.custom_type = c;
        vd.enum_type = en;   // K027
        vd.is_const = is_const;
        scope_declare(binds[i].name, is_const);
        pending_after_.push_back(std::make_unique<ASTNode>(std::move(vd)));
    }
    return tmp_decl;
}

// `dx, dz = f(...);`  -> __tN = f(...);  [pending] dx = __tN._0; dz = __tN._1;
std::unique_ptr<ASTNode> Parser::parse_tuple_assignment() {
    SourceLocation loc(current().line(), current().column());
    std::vector<std::string> names;
    do {
        Token nt = expect(TOKEN_IDENTIFIER, "Expected variable name");
        reject_const_write(nt);
        names.push_back(nt.value());
    } while (match(TOKEN_COMMA));
    expect(TOKEN_ASSIGN, "Expected '='");
    auto init = parse_expression();
    expect(TOKEN_SEMICOLON, "Expected ';' after expression");
    const std::vector<TupleElem>* sig = tuple_sig_of_call(init.get());
    if (!sig) {
        error("coklu atamanin sag tarafi `: (T, T)` bildiren bir fonksiyonun "
              "(bu dosyada ya da ice aktarilan modulde) dogrudan cagrisi olmali / "
              "the right-hand side of a tuple assignment must directly call a "
              "function declared with `: (T, T)` (here or in an imported module)"
              " at line " + std::to_string(loc.line));
    }
    if (sig->size() != names.size()) {
        error(std::to_string(names.size()) + " ad, " + std::to_string(sig->size()) +
              " deger: coklu atama fonksiyonun tip sayisiyla eslesmeli / " +
              std::to_string(names.size()) + " names but the function returns " +
              std::to_string(sig->size()) + " values at line " + std::to_string(loc.line));
    }
    const std::string sname = tuple_struct_name(*sig);
    const std::string tmp = "__t" + std::to_string(tuple_tmp_counter_++);
    auto tmp_decl = make_tuple_temp_decl(tmp, sname, std::move(init), loc);
    for (size_t i = 0; i < names.size(); i++) {
        pending_after_.push_back(std::make_unique<ASTNode>(
            Assignment(names[i], make_tuple_field(tmp, i, loc), loc)));
    }
    return tmp_decl;
}

void Parser::drain_pending(std::vector<std::unique_ptr<ASTNode>>& out) {
    for (auto& s : pending_after_) out.push_back(std::move(s));
    pending_after_.clear();
}

void Parser::reject_pending() {
    if (pending_after_.empty()) return;
    pending_after_.clear();
    error("coklu bildirim/atama ya da `?` burada suslu parantezli govde ister: "
          "`if (x) { float a, b = f(); }` / a tuple binding or `?` needs a braced "
          "block here");
}

DataType Parser::parse_type() {
    DataType base = TYPE_UNKNOWN;
    last_type_custom_name_.reset();
    last_type_qualified_ = false;
    last_type_enum_name_.reset();
    std::string generic_name;          // jenerik iz (sonda last_type_generic_'e)
    std::vector<DataType> generic_args;
    bool matched = true;

    if (match(TOKEN_INT_TYPE)) base = TYPE_INT;
    else if (match(TOKEN_FLOAT_TYPE)) base = TYPE_FLOAT;
    else if (match(TOKEN_STR_TYPE)) base = TYPE_STRING;
    else if (match(TOKEN_BOOL_TYPE)) base = TYPE_BOOL;
    else if (match(TOKEN_ARRAY_TYPE)) base = TYPE_ARRAY;
    else if (match(TOKEN_ARRAY_INT)) base = TYPE_ARRAY_INT;
    else if (match(TOKEN_ARRAY_FLOAT)) base = TYPE_ARRAY_FLOAT;
    else if (match(TOKEN_ARRAY_STR)) base = TYPE_ARRAY_STR;
    else if (match(TOKEN_ARRAY_BOOL)) base = TYPE_ARRAY_BOOL;
    else if (match(TOKEN_ARRAY_JSON)) base = TYPE_ARRAY_JSON;
    else if (match(TOKEN_JSON_TYPE)) base = TYPE_JSON;
    else if (match(TOKEN_VAR)) base = TYPE_UNKNOWN;
    // Enum adi bir TAMSAYI tipidir (P0.2): `Ekran e = Ekran.MENU;`,
    // `func f(Ekran e): Ekran`. Cagiranlar TYPE_CUSTOM disinda yakaladiklari
    // tip adini zaten sifirliyor, yani "Unknown type" uyarisi dogmaz.
    // `g.Point` (K013): takma adli modulun tipi. Struct/enum adlari Tulpar'da
    // (fonksiyonlarin aksine) takma adla yeniden adlandirilmiyor — modulun
    // `Point`u zaten niteliksiz gorunuyor; nitelikli yazim ayni tipi adlar.
    else if (qualified_type_at(0)) {
        advance();  // takma ad
        advance();  // '.'
        const std::string tn = current().value();
        advance();
        last_type_qualified_ = true;
        if (is_enum_name(tn)) { last_type_enum_name_ = tn; base = TYPE_INT; }   // K027
        else { last_type_custom_name_ = tn; base = TYPE_CUSTOM; }
    }
    else if (check(TOKEN_IDENTIFIER) && is_generic_param(current().value())) {
        // Tip parametresi: SILINIR (tipsiz). Iz typeinfer icin tutulur.
        generic_name = current().value();
        advance();
        base = TYPE_UNKNOWN;
    }
    else if (check(TOKEN_IDENTIFIER) && is_enum_name(current().value())) {
        last_type_enum_name_ = current().value();   // K027
        advance();
        base = TYPE_INT;
    }
    else if (check(TOKEN_IDENTIFIER) && generic_structs_.count(current().value()) &&
             peek(1).type() == TOKEN_LESS) {
        // `Kutu<int>` — jenerik struct ornegi; struct'in kendisi tek (silinmis).
        const std::string sn = current().value();
        advance();  // ad
        advance();  // '<'
        std::vector<DataType> args;
        do {
            DataType a = parse_type();
            args.push_back(a);
        } while (match(TOKEN_COMMA));
        expect(TOKEN_GREATER, "Expected '>' after type arguments");
        if (args.size() != generic_structs_[sn])
            error(std::string(tulpar::i18n::tr_en("jenerik struct '", "generic struct '")) + sn +
                  tulpar::i18n::tr_en("' tip argumani sayisi yanlis", "' has the wrong number of type arguments") +
                  " at line " + std::to_string(current().line()));
        last_type_custom_name_ = sn;
        last_type_enum_name_.reset();
        last_type_qualified_ = false;
        generic_args = std::move(args);
        base = TYPE_CUSTOM;
    }
    else if (check(TOKEN_IDENTIFIER)) { last_type_custom_name_ = current().value(); advance(); base = TYPE_CUSTOM; }
    else matched = false;

    if (!matched) {
        error("Expected type name");
        return TYPE_UNKNOWN;
    }

    // `[]` ve `[N]` sonekleri. Birden fazlası (`int[][]`) düz `array`'e
    // düşüyor — motorun iç içe dizi için ayrı bir eleman tipi yok.
    //
    // SABIT BOY (`float[4]`, `mat4[3]`) — G3. BUGUN YAPTIGI: ayrismak ve
    // eleman tipini `[]` ile AYNI sekilde belirlemek. YAPMADIGI: boyutu
    // saklamak, yigina yerlestirmek, sinir denetimi yapmak, ilk deger
    // uretmek. Yani `float[4] v;` calisma zamaninda `float[] v;` ile ayni
    // seydir. Bu BILEREK boyle: amac shader alt kumesinin (tulpar-engine: docs/FAZ8.md
    // T8) ayrisabilmesi; gercek sabit-boy semantigi kutusuz struct/yerlesim
    // isiyle (PLAN §11) birlikte gelir. Boyut SESSIZCE degil, bu yorumla
    // ve raporla dusuruluyor.
    last_fixed_array_n_ = 0;
    last_type_row_ = TYPE_UNKNOWN;
    while (check(TOKEN_LBRACKET)) {
        const TulparTokenType nxt = peek(1).type();
        if (nxt == TOKEN_RBRACKET) {
            advance();  // '['
            advance();  // ']'
            if (is_array_type(base)) last_type_row_ = base;
            base = array_of(base);
            continue;
        }
        if (nxt == TOKEN_INT_LITERAL && peek(2).type() == TOKEN_RBRACKET) {
            advance();  // '['
            const std::string n = current().value();
            advance();  // sayi
            advance();  // ']'
            // 0 ve negatif boyut ayristirma hatasi: `float[0]` bir yazim
            // hatasidir ve sessizce dinamik diziye donusmemeli.
            if (n.empty() || n[0] == '-' || n == "0") {
                error(tulpar::i18n::tr_en(
                    "sabit boy dizi uzunlugu pozitif bir tamsayi olmali",
                    "fixed-size array length must be a positive integer"));
            }
            // N artik DUSMUYOR: bildirimde baslatici yoksa varsayilan degeri
            // bu sayi uretiyor (`int[4] a;` -> dort sifir). Ic ice dizide
            // (`int[2][3]`) sonuncu kazanir; o bicim zaten duz `array`'e
            // dusuyor ve bir soz vermiyor.
            last_fixed_array_n_ = std::atoi(n.c_str());
            if (is_array_type(base)) last_type_row_ = base;
            base = array_of(base);
            continue;
        }
        break;  // `arr[i]` gibi bir ifade — tip sonekini burada bitir.
    }
    if (base != TYPE_INT && base != TYPE_ARRAY_INT) last_type_enum_name_.reset();  // `Renk[][]`
    last_type_generic_ = generic_name.empty() ? std::string()
                         : (base == TYPE_UNKNOWN ? generic_name : generic_name + "[]");
    last_type_generic_args_ = std::move(generic_args);
    return base;
}

// ============================================================================
// Legacy C API Implementation (compatibility bridge)
// ============================================================================

namespace {

static char* dup_cstr(const std::string& value) {
    char* out = static_cast<char*>(malloc(value.size() + 1));
    if (!out) return nullptr;
    std::memcpy(out, value.c_str(), value.size() + 1);
    return out;
}

static ASTNode_C* convert_ast_node(const ASTNode& node);

static void set_loc(ASTNode_C* out, const SourceLocation& loc) {
    out->line = loc.line;
    out->column = loc.column;
}

static ASTNode_C* convert_ast_node_ptr(const std::unique_ptr<ASTNode>& node) {
    return node ? convert_ast_node(*node) : nullptr;
}

static ASTNode_C* convert_ast_node(const ASTNode& node) {
    ASTNode_C* out = static_cast<ASTNode_C*>(std::calloc(1, sizeof(ASTNode_C)));
    if (!out) return nullptr;

    std::visit([&](const auto& n) {
        using T = std::decay_t<decltype(n)>;

        if constexpr (std::is_same_v<T, IntLiteral>) {
            out->type = AST_INT_LITERAL;
            out->value.int_value = n.value;
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, FloatLiteral>) {
            out->type = AST_FLOAT_LITERAL;
            out->value.float_value = n.value;   // double -> double, KIRPMA YOK
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, StringLiteral>) {
            out->type = AST_STRING_LITERAL;
            out->value.string_value = dup_cstr(n.value);
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, BoolLiteral>) {
            out->type = AST_BOOL_LITERAL;
            out->value.bool_value = n.value ? 1 : 0;
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, NullLiteral>) {
            out->type = AST_NULL_LITERAL;
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, Identifier>) {
            out->type = AST_IDENTIFIER;
            out->name = dup_cstr(n.name);
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, BinaryOp>) {
            out->type = AST_BINARY_OP;
            out->left = convert_ast_node_ptr(n.left);
            out->right = convert_ast_node_ptr(n.right);
            out->op = n.op;
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, UnaryOp>) {
            // `await x` is carried as a UnaryOp(op=TOKEN_AWAIT); lower it to a
            // dedicated AST_AWAIT node so the backends can dispatch it cleanly.
            out->type = (n.op == TOKEN_AWAIT) ? AST_AWAIT : AST_UNARY_OP;
            out->left = convert_ast_node_ptr(n.operand);
            out->op = n.op;
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, ArrayLiteral>) {
            out->type = AST_ARRAY_LITERAL;
            out->element_count = static_cast<int>(n.elements.size());
            if (out->element_count > 0) {
                out->elements = static_cast<ASTNode_C**>(std::calloc(out->element_count, sizeof(ASTNode_C*)));
                for (int i = 0; i < out->element_count; ++i) {
                    out->elements[i] = convert_ast_node_ptr(n.elements[i]);
                }
            }
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, ObjectLiteral>) {
            out->type = AST_OBJECT_LITERAL;
            // Destructuring pattern type tag (`Point{...}`) rides on `name`.
            if (!n.type_name.empty()) out->name = dup_cstr(n.type_name);
            out->object_count = static_cast<int>(n.fields.size());
            if (out->object_count > 0) {
                out->object_keys = static_cast<char**>(std::calloc(out->object_count, sizeof(char*)));
                out->object_values = static_cast<ASTNode_C**>(std::calloc(out->object_count, sizeof(ASTNode_C*)));
                for (int i = 0; i < out->object_count; ++i) {
                    out->object_keys[i] = dup_cstr(n.fields[i].first);
                    out->object_values[i] = convert_ast_node_ptr(n.fields[i].second);
                }
            }
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, ArrayAccess>) {
            out->type = AST_ARRAY_ACCESS;
            out->left = convert_ast_node_ptr(n.object);
            out->index = convert_ast_node_ptr(n.index);
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, FunctionCall>) {
            out->type = AST_FUNCTION_CALL;
            out->name = dup_cstr(n.name);
            out->argument_count = static_cast<int>(n.arguments.size());
            if (out->argument_count > 0) {
                out->arguments = static_cast<ASTNode_C**>(std::calloc(out->argument_count, sizeof(ASTNode_C*)));
                for (int i = 0; i < out->argument_count; ++i) {
                    out->arguments[i] = convert_ast_node_ptr(n.arguments[i]);
                }
            }
            out->receiver = convert_ast_node_ptr(n.receiver);
            out->callee = convert_ast_node_ptr(n.callee);
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, VariableDecl>) {
            out->type = AST_VARIABLE_DECL;
            out->name = dup_cstr(n.name);
            out->data_type = n.data_type;
            out->right = convert_ast_node_ptr(n.initializer);
            out->is_moved = n.is_moved ? 1 : 0;
            // Pipe `Point p;` style custom-type names through to the
            // C-bridge so the AOT codegen can resolve them against
            // backend->struct_types. We reuse `return_custom_type` as
            // the carrier slot — it is unused on VAR_DECL nodes and its
            // free lifecycle is already covered by ast_node_free.
            if (n.custom_type.has_value()) {
                out->return_custom_type = dup_cstr(n.custom_type.value());
            }
            if (n.elem_custom_type.has_value()) {
                out->elem_custom_type = dup_cstr(n.elem_custom_type.value());  // P1.1
            }
            out->row_type = n.row_type;
            out->is_thread_local = n.is_thread_local ? 1 : 0;   // K040
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, Assignment>) {
            out->type = AST_ASSIGNMENT;
            out->name = dup_cstr(n.name);
            // Complex lvalue: emit `left` so codegen sees AST_ARRAY_ACCESS etc.
            if (n.target) {
                out->left = convert_ast_node_ptr(n.target);
            }
            out->right = convert_ast_node_ptr(n.value);
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, CompoundAssign>) {
            out->type = AST_COMPOUND_ASSIGN;
            out->name = dup_cstr(n.name);
            // Karmasik hedef (`a[i] += 5`): Assignment ile ayni slot.
            if (n.target) {
                out->left = convert_ast_node_ptr(n.target);
            }
            out->right = convert_ast_node_ptr(n.value);
            out->op = n.op;
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, IncrementOp>) {
            out->type = AST_INCREMENT;
            out->name = dup_cstr(n.name);
            if (n.target) out->left = convert_ast_node_ptr(n.target);
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, DecrementOp>) {
            out->type = AST_DECREMENT;
            out->name = dup_cstr(n.name);
            if (n.target) out->left = convert_ast_node_ptr(n.target);
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, FunctionDecl>) {
            out->type = AST_FUNCTION_DECL;
            out->name = dup_cstr(n.name);
            out->is_async = n.is_async ? 1 : 0;
            out->param_count = static_cast<int>(n.parameters.size());
            out->return_type = n.return_type;
            if (n.return_custom_type.has_value()) {
                out->return_custom_type = dup_cstr(n.return_custom_type.value());
            }
            if (out->param_count > 0) {
                out->parameters = static_cast<ASTNode_C**>(std::calloc(out->param_count, sizeof(ASTNode_C*)));
                for (int i = 0; i < out->param_count; ++i) {
                    ASTNode_C* param = static_cast<ASTNode_C*>(std::calloc(1, sizeof(ASTNode_C)));
                    param->type = AST_VARIABLE_DECL;
                    param->name = dup_cstr(n.parameters[i].name);
                    param->data_type = n.parameters[i].type;
                    param->row_type = n.parameters[i].row_type;
                    if (n.parameters[i].custom_type.has_value()) {
                        param->return_custom_type = dup_cstr(n.parameters[i].custom_type.value());
                    }
                    if (n.parameters[i].elem_custom_type.has_value()) {
                        param->elem_custom_type = dup_cstr(n.parameters[i].elem_custom_type.value());  // P1.1
                    }
                    // Varsayilan deger parametre dugumunun `init`inde.
                    if (n.parameters[i].default_value)
                        param->init = convert_ast_node(*n.parameters[i].default_value);
                    out->parameters[i] = param;
                }
            }
            out->body = convert_ast_node_ptr(n.body);
            if (n.receiver_type.has_value()) {
                out->receiver_type_name = dup_cstr(n.receiver_type.value());
            }
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, IfStatement>) {
            out->type = AST_IF;
            out->condition = convert_ast_node_ptr(n.condition);
            out->then_branch = convert_ast_node_ptr(n.then_branch);
            out->else_branch = convert_ast_node_ptr(n.else_branch);
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, TernaryOp>) {
            // Conditional expression — reuses the if-node's condition/then/else
            // slots; the backend lowers AST_TERNARY to a value-producing phi.
            out->type = AST_TERNARY;
            out->condition = convert_ast_node_ptr(n.condition);
            out->then_branch = convert_ast_node_ptr(n.then_branch);
            out->else_branch = convert_ast_node_ptr(n.else_branch);
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, WhileLoop>) {
            out->type = AST_WHILE;
            out->condition = convert_ast_node_ptr(n.condition);
            out->body = convert_ast_node_ptr(n.body);
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, ForLoop>) {
            out->type = AST_FOR;
            out->init = convert_ast_node_ptr(n.init);
            out->condition = convert_ast_node_ptr(n.condition);
            out->increment = convert_ast_node_ptr(n.increment);
            out->body = convert_ast_node_ptr(n.body);
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, ForInLoop>) {
            out->type = AST_FOR_IN;
            out->name = dup_cstr(n.variable);
            out->iterable = convert_ast_node_ptr(n.iterable);
            out->body = convert_ast_node_ptr(n.body);
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, ReturnStatement>) {
            out->type = AST_RETURN;
            out->return_value = convert_ast_node_ptr(n.value);
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, BreakStatement>) {
            out->type = AST_BREAK;
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, ContinueStatement>) {
            out->type = AST_CONTINUE;
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, Block>) {
            out->type = AST_BLOCK;
            out->statement_count = static_cast<int>(n.statements.size());
            if (out->statement_count > 0) {
                out->statements = static_cast<ASTNode_C**>(std::calloc(out->statement_count, sizeof(ASTNode_C*)));
                for (int i = 0; i < out->statement_count; ++i) {
                    out->statements[i] = convert_ast_node_ptr(n.statements[i]);
                }
            }
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, Program>) {
            out->type = AST_PROGRAM;
            out->statement_count = static_cast<int>(n.statements.size());
            if (out->statement_count > 0) {
                out->statements = static_cast<ASTNode_C**>(std::calloc(out->statement_count, sizeof(ASTNode_C*)));
                for (int i = 0; i < out->statement_count; ++i) {
                    out->statements[i] = convert_ast_node_ptr(n.statements[i]);
                }
            }
            out->line = 1;
            out->column = 1;
        } else if constexpr (std::is_same_v<T, TryCatch>) {
            out->type = AST_TRY_CATCH;
            out->try_block = convert_ast_node_ptr(n.try_block);
            out->catch_var = dup_cstr(n.catch_var);
            out->catch_block = convert_ast_node_ptr(n.catch_block);
            out->finally_block = convert_ast_node_ptr(n.finally_block);
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, ThrowStatement>) {
            out->type = AST_THROW;
            out->throw_expr = convert_ast_node_ptr(n.expression);
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, ImportStatement>) {
            out->type = AST_IMPORT;
            // Legacy AOT path reads import path from value.string_value.
            out->value.string_value = dup_cstr(n.path);
            // The C-bridge AST has no dedicated `alias` field, but `name` is
            // unused by the AST_IMPORT consumers (AOT + VM both read the path
            // from value.string_value). Repurpose `name` to carry the alias —
            // empty string when the user wrote `import "x";` without `as`.
            out->name = dup_cstr(n.alias);
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, TypeDecl>) {
            out->type = AST_TYPE_DECL;
            out->name = dup_cstr(n.name);
            out->field_count = static_cast<int>(n.field_names.size());
            if (out->field_count > 0) {
                out->field_names = static_cast<char**>(std::calloc(out->field_count, sizeof(char*)));
                out->field_types = static_cast<DataType*>(std::calloc(out->field_count, sizeof(DataType)));
                out->field_custom_types = static_cast<char**>(std::calloc(out->field_count, sizeof(char*)));
                out->field_defaults = static_cast<ASTNode_C**>(std::calloc(out->field_count, sizeof(ASTNode_C*)));
                for (int i = 0; i < out->field_count; ++i) {
                    out->field_names[i] = dup_cstr(n.field_names[i]);
                    out->field_types[i] = n.field_types[i];
                    if (n.field_custom_types[i].has_value()) {
                        out->field_custom_types[i] = dup_cstr(n.field_custom_types[i].value());
                    }
                    out->field_defaults[i] = convert_ast_node_ptr(n.field_defaults[i]);
                }
                out->repr_c = n.repr_c ? 1 : 0;   // K036
                bool any_bits = false;
                for (unsigned char b : n.field_bits) any_bits = any_bits || b != 0;
                if (any_bits) {
                    out->field_bits = static_cast<unsigned char*>(
                        std::calloc(out->field_count, sizeof(unsigned char)));
                    for (int i = 0; i < out->field_count && i < (int)n.field_bits.size(); ++i)
                        out->field_bits[i] = n.field_bits[i];
                }
            }
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, EnumDecl>) {
            // Codegen icin no-op; LSP uyeleri buradan okur. Uye degeri
            // AST_INT_LITERAL olarak field_defaults'ta (ast_node_free
            // field_defaults'i zaten geziyor, ek serbest birakma yok).
            out->type = AST_ENUM_DECL;
            out->name = dup_cstr(n.name);
            out->field_count = static_cast<int>(n.members.size());
            if (out->field_count > 0) {
                out->field_names = static_cast<char**>(std::calloc(out->field_count, sizeof(char*)));
                out->field_defaults = static_cast<ASTNode_C**>(std::calloc(out->field_count, sizeof(ASTNode_C*)));
                for (int i = 0; i < out->field_count; ++i) {
                    out->field_names[i] = dup_cstr(n.members[i].first);
                    ASTNode_C* v = static_cast<ASTNode_C*>(std::calloc(1, sizeof(ASTNode_C)));
                    v->type = AST_INT_LITERAL;
                    v->value.int_value = n.members[i].second;
                    set_loc(v, n.loc);
                    out->field_defaults[i] = v;
                }
            }
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, LambdaExpr>) {
            out->type = AST_LAMBDA;
            out->param_count = static_cast<int>(n.parameters.size());
            if (out->param_count > 0) {
                out->parameters = static_cast<ASTNode_C**>(std::calloc(out->param_count, sizeof(ASTNode_C*)));
                for (int i = 0; i < out->param_count; ++i) {
                    ASTNode_C* param = static_cast<ASTNode_C*>(std::calloc(1, sizeof(ASTNode_C)));
                    param->type = AST_VARIABLE_DECL;
                    param->name = dup_cstr(n.parameters[i].name);
                    param->data_type = n.parameters[i].type;
                    param->row_type = n.parameters[i].row_type;
                    if (n.parameters[i].custom_type.has_value()) {
                        param->return_custom_type = dup_cstr(n.parameters[i].custom_type.value());
                    }
                    if (n.parameters[i].elem_custom_type.has_value()) {
                        param->elem_custom_type = dup_cstr(n.parameters[i].elem_custom_type.value());  // P1.1
                    }
                    out->parameters[i] = param;
                }
            }
            out->body = convert_ast_node_ptr(n.body);
            set_loc(out, n.loc);
        } else if constexpr (std::is_same_v<T, MatchExpr>) {
            out->type = AST_MATCH;
            out->condition = convert_ast_node_ptr(n.subject);
            // Non-wildcard arms land in parallel elements[]/arguments[]
            // (pattern[i] ⇒ body[i]); the `_` wildcard body goes to
            // else_branch. Codegen evaluates the subject once and compares
            // it to each pattern, falling back to the wildcard.
            int arm_count = 0;
            for (const auto& arm : n.arms) if (arm.pattern) arm_count++;
            out->element_count = arm_count;
            out->argument_count = arm_count;
            if (arm_count > 0) {
                out->elements = static_cast<ASTNode_C**>(std::calloc(arm_count, sizeof(ASTNode_C*)));
                out->arguments = static_cast<ASTNode_C**>(std::calloc(arm_count, sizeof(ASTNode_C*)));
            }
            int idx = 0;
            for (const auto& arm : n.arms) {
                if (!arm.pattern) {
                    out->else_branch = convert_ast_node_ptr(arm.body);
                } else {
                    out->elements[idx] = convert_ast_node_ptr(arm.pattern);
                    out->arguments[idx] = convert_ast_node_ptr(arm.body);
                    idx++;
                }
            }
            set_loc(out, n.loc);
        }
    }, node.value);

    return out;
}

static void ast_node_free_recursive(ASTNode_C* node) {
    if (!node) return;

    ast_node_free_recursive(node->left);
    ast_node_free_recursive(node->right);
    ast_node_free_recursive(node->body);
    ast_node_free_recursive(node->condition);
    ast_node_free_recursive(node->then_branch);
    ast_node_free_recursive(node->else_branch);
    ast_node_free_recursive(node->init);
    ast_node_free_recursive(node->increment);
    ast_node_free_recursive(node->iterable);
    ast_node_free_recursive(node->return_value);
    ast_node_free_recursive(node->index);
    ast_node_free_recursive(node->receiver);
    ast_node_free_recursive(node->callee);
    ast_node_free_recursive(node->try_block);
    ast_node_free_recursive(node->catch_block);
    ast_node_free_recursive(node->finally_block);
    ast_node_free_recursive(node->throw_expr);

    for (int i = 0; i < node->statement_count; ++i) ast_node_free_recursive(node->statements[i]);
    for (int i = 0; i < node->argument_count; ++i) ast_node_free_recursive(node->arguments[i]);
    for (int i = 0; i < node->element_count; ++i) ast_node_free_recursive(node->elements[i]);
    for (int i = 0; i < node->object_count; ++i) ast_node_free_recursive(node->object_values[i]);
    for (int i = 0; i < node->param_count; ++i) ast_node_free_recursive(node->parameters[i]);
    for (int i = 0; i < node->field_count; ++i) ast_node_free_recursive(node->field_defaults[i]);

    if (node->type == AST_STRING_LITERAL) {
        free(node->value.string_value);
    }

    switch (node->type) {
        case AST_IDENTIFIER:
        case AST_VARIABLE_DECL:
        case AST_ASSIGNMENT:
        case AST_COMPOUND_ASSIGN:
        case AST_INCREMENT:
        case AST_DECREMENT:
        case AST_FUNCTION_DECL:
        case AST_IMPORT:
        case AST_TYPE_DECL:
        case AST_ENUM_DECL:
        case AST_FOR_IN:
        case AST_FUNCTION_CALL:
            free(node->name);
            break;
        default:
            break;
    }

    if (node->type == AST_FUNCTION_DECL) {
        free(node->return_custom_type);
        free(node->receiver_type_name);
    }

    if (node->type == AST_TRY_CATCH) {
        free(node->catch_var);
    }

    if (node->field_names) {
        for (int i = 0; i < node->field_count; ++i) free(node->field_names[i]);
        free(node->field_names);
    }
    if (node->field_custom_types) {
        for (int i = 0; i < node->field_count; ++i) free(node->field_custom_types[i]);
        free(node->field_custom_types);
    }
    if (node->object_keys) {
        for (int i = 0; i < node->object_count; ++i) free(node->object_keys[i]);
        free(node->object_keys);
    }
    if (node->argument_names) {
        for (int i = 0; i < node->argument_count; ++i) free(node->argument_names[i]);
        free(node->argument_names);
    }

    free(node->field_types);
    free(node->field_bits);
    free(node->elem_custom_type);
    free(node->field_types_nodes);
    free(node->field_defaults);
    free(node->statements);
    free(node->arguments);
    free(node->elements);
    free(node->object_values);
    free(node->parameters);
    free(node);
}

} // namespace

extern "C" {

Parser_C *parser_create(Token **tokens, int token_count) {
    if (!tokens || token_count <= 0) return nullptr;
    Parser_C* parser = static_cast<Parser_C*>(std::calloc(1, sizeof(Parser_C)));
    if (!parser) return nullptr;
    parser->tokens = tokens;
    parser->token_count = token_count;
    parser->position = 0;
    parser->current_token = tokens[0];
    return parser;
}

void parser_free(Parser_C *parser) {
    free(parser);
}

ASTNode_C *parser_parse(Parser_C *parser) {
    if (!parser || !parser->tokens || parser->token_count <= 0) return nullptr;

    // Reset the per-parse error counter. Callers (REPL, LSP, embedded
    // re-parses) invoke parser_parse repeatedly without going through
    // parser_set_source_context; without this reset a single failing
    // parse would poison every subsequent call because the `g_parser_
    // error_count > 0` guard below would short-circuit them all and
    // silently return nullptr — i.e. the REPL would look like print()
    // does nothing after the first syntax error.
    g_parser_error_count = 0;

    std::vector<Token> token_vec;
    token_vec.reserve(parser->token_count);
    for (int i = 0; i < parser->token_count; ++i) {
        if (parser->tokens[i]) {
            token_vec.push_back(*parser->tokens[i]);
        }
    }
    if (token_vec.empty() || token_vec.back().type() != TOKEN_EOF) {
        token_vec.emplace_back(TOKEN_EOF, "", 0, 0);
    }

    try {
        Parser modern_parser(std::move(token_vec));
        std::unique_ptr<ASTNode> modern_ast = modern_parser.parse();
        if (!modern_ast) return nullptr;
        // Even if parse() recovered and returned a partial AST, refuse to
        // proceed when any Parser::error fired — codegen on broken syntax
        // produces misleading "[AOT] Successfully created" output and the
        // user thinks their bad source compiled cleanly.
        if (g_parser_error_count > 0) return nullptr;
        return convert_ast_node(*modern_ast);
    } catch (const std::exception& e) {
        // Pretty diagnostic was already emitted by Parser::error(); the
        // throw here just propagates control back up.
        (void)e;
        return nullptr;
    }
}

ASTNode_C *ast_node_create(ASTNodeType type) {
    ASTNode_C* node = static_cast<ASTNode_C*>(std::calloc(1, sizeof(ASTNode_C)));
    if (!node) return nullptr;
    node->type = type;
    return node;
}

void ast_node_free(ASTNode_C *node) {
    ast_node_free_recursive(node);
}

void ast_print(ASTNode_C *node, int indent) {
    if (!node) return;
    for (int i = 0; i < indent; ++i) std::printf("  ");
    std::printf("ASTNode(type=%d)\n", static_cast<int>(node->type));
    for (int i = 0; i < node->statement_count; ++i) {
        ast_print(node->statements[i], indent + 1);
    }
}

} // extern "C"
