#!/usr/bin/env python3
"""Kucuk blok havuzu (2026-12-29): birakilan kap belleginin hemen yeniden
kullanilmasi yasayan degeri bozmamali. Paket (tests/havuz_omru.test.tpr) havuzlu,
havuzsuz ve zehirli kosuda gecer; TULPAR_HAVUZ_SINAMA=1 (ayni blok iki kaba
verilir) onu DUSURMELI. valgrind varsa havuzsuz ikili hatasiz kosmali.
Kullanim: havuz_omru.py [./tulpar]"""
import os, shutil, subprocess, sys, tempfile

T = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else './tulpar')
P = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'havuz_omru.test.tpr')
EXE = '.exe' if os.name == 'nt' else ''


def kos(cmd, sure=300, **env):
    try:
        r = subprocess.run(cmd, capture_output=True, timeout=sure, env={**os.environ, **env})
    except subprocess.TimeoutExpired:
        return False, 'sure asimi'
    c = (r.stdout + r.stderr).decode('utf-8', 'replace')
    return r.returncode == 0 and 'Tests:' in c, c


def main():
    with tempfile.TemporaryDirectory() as d:
        ikili = os.path.join(d, 'p')
        r = subprocess.run([T, 'build', P, ikili], capture_output=True)
        if r.returncode:
            print('HATA: derlenmedi', r.stderr.decode('utf-8', 'replace')); return 1
        if not os.path.exists(ikili): ikili += EXE
        for ad, env in (('havuzlu', {}), ('havuzsuz', {'TULPAR_NO_HAVUZ': '1'}),
                        ('zehirli', {'TULPAR_ARENA_ZEHIR': '1'})):
            iyi, c = kos([ikili], **env)
            if not iyi:
                print(f'HATA: {ad} kosu dustu\n{c}'); return 1
        if kos([ikili], 20, TULPAR_HAVUZ_SINAMA='1')[0]:
            print('HATA: bozuk havuz yakalanmadi — bu sinama olcmuyor'); return 1
        vg = 'valgrind yok, atlandi'
        if shutil.which('valgrind') and sys.platform.startswith('linux'):
            iyi, c = kos(['valgrind', '-q', '--error-exitcode=9', '--max-stackframe=99999999', ikili],
                         TULPAR_NO_HAVUZ='1')
            if not iyi:
                print('HATA: valgrind', c[-4000:]); return 1
            vg = 'valgrind temiz'
        print(f'havuz omru: havuzlu/havuzsuz/zehirli gecti, bozuk havuz yakalandi, {vg}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
