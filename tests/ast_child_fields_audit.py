#!/usr/bin/env python3
"""ASTNode_C'nin TUM cocuk alanlari codegen'in AST gezicilerinde var mi?

Neden gerekli: gezici bir alt agaci atlarsa, dongu-sekli kanitindaki
"govdede cagri yok" iddiasi DELINIR — atlanan dalda bir `push` durabilir ve
onbellek bayat kalir (bellek bozulmasi). Ikinci gezici (llvm_num_types.cpp)
sayi yuvasi kanitinin: orada atlanan bir alt agac, degiskene yazilan sayi
OLMAYAN bir degerin gorulmemesi demek. Alan eklemek serbest, atlamak degil.
Bu denetim ./build.sh suites icinde kosuyor.
"""
import re, sys, pathlib
root = pathlib.Path(__file__).resolve().parent.parent
struct = re.search(r'typedef struct ASTNode_C \{(.*?)\n\} ASTNode_C;',
                   (root/'src/parser/parser.hpp').read_text(), re.S).group(1)
declared = set(re.findall(r'struct ASTNode_C \*+\s*([a-z_]+)', struct))
bad = False
for rel in ('src/aot/llvm_array_shape.cpp', 'src/aot/llvm_num_types.cpp'):
    walker = (root/rel).read_text()
    start = re.search(r'static (?:bool|void) walk_all\(', walker).start()
    body = walker[start:walker.index('\n}\n', start)]
    covered = set(re.findall(r'n->([a-z_]+)', body))
    missing = sorted(declared - covered)
    if missing:
        bad = True
        print("HATA: gezici su cocuk alanlarini atliyor: " + ", ".join(missing))
        print(f"  -> {rel} icindeki walk_all()'a ekle.")
if bad:
    sys.exit(1)
print(f"ast_child_fields_audit: {len(declared)} cocuk alaninin hepsi iki gezicide de geziliyor")
