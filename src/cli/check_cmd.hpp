#ifndef TULPAR_CHECK_CMD_HPP
#define TULPAR_CHECK_CMD_HPP

namespace tulpar {

// `tulpar check [--json] [--strict] <file.tpr>` — programi CALISTIRMADAN butun
// tanilari toplar: ayristirma + tip denetimi + kodgen denetimi (link yok).
// `--json`: tanilar stdout'a tek JSON nesnesi olarak (yapay zeka araclari, CI).
// `strict_default`: tulpar.toml `strict` / TULPAR_STRICT.
// Cikis: 0 = hata yok, 1 = hata var, 2 = kullanim / dosya hatasi.
int check_cmd_main(int argc, char **argv, bool strict_default);

}  // namespace tulpar

#endif
