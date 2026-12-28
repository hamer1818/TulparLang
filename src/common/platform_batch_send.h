#ifndef TULPAR_PLATFORM_BATCH_SEND_H
#define TULPAR_PLATFORM_BATCH_SEND_H

// Birden cok sokete BLOKLAMADAN gonderim, tek cekirdek gecisiyle.
//
// Linux'ta io_uring (IORING_OP_SEND + MSG_DONTWAIT): N yanit = 1 sistem
// cagrisi. Kazanc yalniz gecis maliyeti degil: ayni makinedeki istemciyi
// uyandiran her send() donusunde cekirdek sunucuyu kesip istemciye
// geciyordu; toplu gonderimde bu kesinti yanit basina degil toplu is basina.
// Halka kurulamazsa (eski cekirdek, Docker'in varsayilan seccomp profili,
// kernel.io_uring_disabled, TULPAR_HTTP_URING=0) ve diger platformlarda
// ayni is tek tek tulpar_socket_send_nb ile yapilir.
//
// Android ve web disarida: Android'in uygulama seccomp suzgeci bilinmeyen
// cagriyi hata ile degil SIGSYS ile sureci oldurerek karsilar.

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include "platform_sockets.h"

struct TulparSendItem {
    int64_t fd;
    const char *buf;  // okumada hedef tampon (yazilabilir olmali)
    size_t len;
    long sent;  // >0 giden/gelen bayt, 0 soket dolu/bos, -1 hata (okumada kapanis da)
};

#if defined(__linux__) && !defined(__ANDROID__) && !defined(__EMSCRIPTEN__) && \
    defined(__has_include)
#if __has_include(<linux/io_uring.h>)
#include <linux/io_uring.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#if defined(__NR_io_uring_setup) && defined(IORING_FEAT_CUR_PERSONALITY)
#define TULPAR_HAS_URING_SEND 1
#endif
#endif
#endif

#ifdef TULPAR_HAS_URING_SEND
#define TULPAR_URING_DEPTH 64

// Iplige ozel: her olay dongusunun kendi halkasi var, kilit gerekmez.
struct TulparUring {
    int state = 0;  // 0 denenmedi, 1 acik, -1 kullanilamiyor
    int fd = -1;
    void *ring = nullptr;
    size_t ring_size = 0;
    struct io_uring_sqe *sqes = nullptr;
    size_t sqes_size = 0;
    unsigned *sq_tail = nullptr, *sq_array = nullptr;
    unsigned *cq_head = nullptr, *cq_tail = nullptr;
    unsigned sq_mask = 0, cq_mask = 0;
    struct io_uring_cqe *cqes = nullptr;

    void close_ring() {
        if (sqes) munmap(sqes, sqes_size);
        if (ring) munmap(ring, ring_size);
        if (fd >= 0) close(fd);
        sqes = nullptr;
        ring = nullptr;
        fd = -1;
        state = -1;
    }
    bool open_ring() {
        if (state) return state > 0;
        state = -1;
        const char *e = getenv("TULPAR_HTTP_URING");
        if (e && e[0] == '0') return false;
        struct io_uring_params p = {};
        fd = (int)syscall(__NR_io_uring_setup, TULPAR_URING_DEPTH, &p);
        if (fd < 0) return false;
        // IORING_OP_SEND/RECV 5.6'da geldi; 5.4/5.5 halkayi acar ama her isi
        // -EINVAL ile bitirir ve saglam baglanti "kapandi" sanilirdi.
        // CUR_PERSONALITY da 5.6'nin bayragi: surum denetimi yerine o.
        const unsigned need = IORING_FEAT_SINGLE_MMAP | IORING_FEAT_CUR_PERSONALITY;
        if ((p.features & need) != need) {
            close_ring();
            return false;
        }
        size_t sq = p.sq_off.array + p.sq_entries * sizeof(unsigned);
        size_t cq = p.cq_off.cqes + p.cq_entries * sizeof(struct io_uring_cqe);
        ring_size = sq > cq ? sq : cq;
        void *m = mmap(nullptr, ring_size, PROT_READ | PROT_WRITE,
                       MAP_SHARED | MAP_POPULATE, fd, IORING_OFF_SQ_RING);
        if (m == MAP_FAILED) {
            close_ring();
            return false;
        }
        ring = m;
        sqes_size = p.sq_entries * sizeof(struct io_uring_sqe);
        m = mmap(nullptr, sqes_size, PROT_READ | PROT_WRITE,
                 MAP_SHARED | MAP_POPULATE, fd, IORING_OFF_SQES);
        if (m == MAP_FAILED) {
            close_ring();
            return false;
        }
        sqes = (struct io_uring_sqe *)m;
        char *r = (char *)ring;
        sq_tail = (unsigned *)(r + p.sq_off.tail);
        sq_array = (unsigned *)(r + p.sq_off.array);
        sq_mask = *(unsigned *)(r + p.sq_off.ring_mask);
        cq_head = (unsigned *)(r + p.cq_off.head);
        cq_tail = (unsigned *)(r + p.cq_off.tail);
        cq_mask = *(unsigned *)(r + p.cq_off.ring_mask);
        cqes = (struct io_uring_cqe *)(r + p.cq_off.cqes);
        state = 1;
        return true;
    }
    // it[0..n) gonderilir, n <= TULPAR_URING_DEPTH. false: halka bozuldu ve
    // kapatildi; `sent` degeri kUnknown kalanlar cekirdege hic verilmedi.
    static constexpr long kUnknown = -2;
    bool run(TulparSendItem *it, unsigned n, bool recv) {
        unsigned tail = *sq_tail;
        for (unsigned i = 0; i < n; i++) {
            unsigned idx = (tail + i) & sq_mask;
            struct io_uring_sqe *s = &sqes[idx];
            *s = {};
            s->opcode = recv ? IORING_OP_RECV : IORING_OP_SEND;
            s->fd = (int)it[i].fd;
            s->addr = (uint64_t)(uintptr_t)it[i].buf;
            s->len = (unsigned)(it[i].len > 0x7fffffff ? 0x7fffffff : it[i].len);
            s->msg_flags = MSG_DONTWAIT | MSG_NOSIGNAL;
            s->user_data = i;
            sq_array[idx] = idx;
            it[i].sent = kUnknown;
        }
        __atomic_store_n(sq_tail, tail + n, __ATOMIC_RELEASE);
        unsigned given = 0, done = 0;
        while (done < n) {
            long rc = syscall(__NR_io_uring_enter, fd, n - given, n - done,
                              IORING_ENTER_GETEVENTS, nullptr, 0);
            if (rc < 0 && errno != EINTR) {
                if (given > done) continue;  // verilenlerin sonucu beklenir
                close_ring();
                return false;
            }
            if (rc > 0) given += (unsigned)rc;
            unsigned head = *cq_head;
            unsigned end = __atomic_load_n(cq_tail, __ATOMIC_ACQUIRE);
            for (; head != end; head++, done++) {
                struct io_uring_cqe *c = &cqes[head & cq_mask];
                int r = c->res;
                it[c->user_data].sent =
                    r > 0 ? r
                    : r == 0 ? (recv ? -1 : 0)
                    : (r == -EAGAIN || r == -EINTR) ? 0 : -1;
            }
            __atomic_store_n(cq_head, head, __ATOMIC_RELEASE);
        }
        return true;
    }
};
#endif

// Iplige ozel halka; kurulamadiysa (ya da platformda yoksa) biriktirmenin
// kazanci da yoktur, cagiran bu durumda hic biriktirmemeli.
#ifdef TULPAR_HAS_URING_SEND
static inline TulparUring *tulpar_uring_mine(void) {
    static thread_local TulparUring *ring = nullptr;  // cikista yikilmaz
    if (!ring) ring = new TulparUring();
    return ring;
}
#endif
static inline bool tulpar_socket_batch_available(void) {
#ifdef TULPAR_HAS_URING_SEND
    return tulpar_uring_mine()->open_ring();
#else
    return false;
#endif
}

// Her ogenin `sent` alanini doldurur; siralama ve bloklamama garantisi
// tulpar_socket_send_nb ile aynidir.
static inline void tulpar_socket_send_batch(TulparSendItem *it, size_t n) {
#ifdef TULPAR_HAS_URING_SEND
    if (n > 1) {
        TulparUring *ring = tulpar_uring_mine();
        while (n > 1 && ring->open_ring()) {
            unsigned k = n > TULPAR_URING_DEPTH ? TULPAR_URING_DEPTH : (unsigned)n;
            if (!ring->run(it, k, false)) {
                for (unsigned i = 0; i < k; i++)
                    if (it[i].sent == TulparUring::kUnknown)
                        it[i].sent = tulpar_socket_send_nb((socket_t)it[i].fd,
                                                           it[i].buf, it[i].len);
            }
            it += k;
            n -= k;
        }
    }
#endif
    for (size_t i = 0; i < n; i++)
        it[i].sent = tulpar_socket_send_nb((socket_t)it[i].fd, it[i].buf, it[i].len);
}

// Bekleyen baytlari bloklamadan toplu okur (tulpar_socket_recv_nb ikizi).
// false: halka yok, hicbir sey okunmadi. n <= TULPAR_BATCH_MAX.
#define TULPAR_BATCH_MAX 64
static inline bool tulpar_socket_recv_batch(TulparSendItem *it, size_t n) {
#ifdef TULPAR_HAS_URING_SEND
    TulparUring *ring = tulpar_uring_mine();
    if (n == 0 || n > TULPAR_URING_DEPTH || !ring->open_ring()) return false;
    if (!ring->run(it, (unsigned)n, true)) {
        for (size_t i = 0; i < n; i++)
            if (it[i].sent == TulparUring::kUnknown)
                it[i].sent = tulpar_socket_recv_nb((socket_t)it[i].fd,
                                                   (char *)it[i].buf, it[i].len);
    }
    return true;
#else
    (void)it;
    (void)n;
    return false;
#endif
}

#endif
