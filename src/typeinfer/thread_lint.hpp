#ifndef TULPAR_THREAD_LINT_HPP
#define TULPAR_THREAD_LINT_HPP

#include "../parser/ast_nodes.hpp"
#include <string>
#include <vector>

namespace tulpar {

// Veri yarisi denetimi (Rust'in Send/Sync'ine en yakin sey).
//
// Kapanis cumlesi: "Bir global'e en az iki thread baglamindan ayni anda
// erisiliyor, en az biri yaziyor ve ortak bir mutex yok" -> tani.
// Nasil calistigi ve neyi goremedigi: thread_lint.cpp basi.
struct LintModul {
  const ASTNode *ast;  // Program
  std::string yol;     // tani icin kaynak yolu
  std::string takma;   // `import "m" as takma` ("" = duz)
};

// `warning_mode` true ise `[typecheck]` satiri, degilse `Type Error:` basar.
// Bulgu sayisini dondurur.
int thread_lint_run(const ASTNode *program, const std::string &source_path,
                    bool warning_mode, const std::vector<LintModul> &moduller = {});

} // namespace tulpar

#endif
