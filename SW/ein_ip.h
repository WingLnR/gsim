/* ================================================================
 * Địa chỉ của EIN Acceleration IP (index = địa chỉ byte / 4)
 *
 * EIN_NQ phải bằng tham số NQ của IP trong Vivado. Bản NQ <= 16 dùng
 * cùng địa chỉ với bản 10 qubit cũ.
 *     gcc -DEIN_NQ=16 ...
 * ================================================================ */
#ifndef EIN_IP_H
#define EIN_IP_H

#include <stdint.h>

/* Phải giống Address Editor trong Vivado */
#define EIN_IP_BASE_ADDR     0xA0000000UL

#ifndef EIN_NQ
#define EIN_NQ               64
#endif

#define EIN_Q_BITS           (EIN_NQ <= 16 ? 4 : EIN_NQ <= 32 ? 5 : EIN_NQ <= 64 ? 6 : 7)
#define EIN_IP_MAP_SIZE      (4UL << (2 * EIN_Q_BITS + 4))      /* NQ = 64: 256 KB */

/* Ghi: bảng, N và lệnh */
#define REG_TABLE(q, sel)    ((uint32_t)(8 * (q) + (sel)))
#define REG_N_OFFSET         (1U << (EIN_Q_BITS + 4))
#define REG_LOAD_OFFSET      (REG_N_OFFSET + 1U)
#define REG_START_OFFSET     (REG_N_OFFSET + 2U)
#define REG_STOP_OFFSET      (REG_N_OFFSET + 3U)
#define REG_DIRECT_OFFSET    (REG_N_OFFSET + 4U)

#define SEL_OPEN_X           0
#define SEL_OPEN_Y           1
#define SEL_CLOSE_X          2
#define SEL_CLOSE_Y          3
#define SEL_PASS             4                 /* Z              */
#define SEL_X                5                 /* mở X và đóng X */
#define SEL_Y                6                 /* mở Y và đóng Y */

/* Đọc: e_in của chuỗi đóng ở qubit q, S thứ i, y = 0 là X, 1 là Y */
#define REG_E(bank, q, i, y) \
    ((((((uint32_t)(bank) << EIN_Q_BITS) | (uint32_t)(q)) << (EIN_Q_BITS + 1)) | (uint32_t)(i)) << 1 | (uint32_t)(y))
/* Cộng thêm khi GHI e_in, và khi ĐỌC LẠI bảng */
#define REG_UPPER            (1U << (2 * EIN_Q_BITS + 3))
#define REG_READY_OFFSET     (3U << (2 * EIN_Q_BITS + 2))
#define REG_CYCLES_OFFSET    (REG_READY_OFFSET + 1U)  /* chu kỳ START -> READ do mạch đếm */
#define REG_NPE_OFFSET       (REG_READY_OFFSET + 2U)  /* số PE của bitstream đang nạp    */

static inline void write_reg(volatile uint32_t *base, uint32_t offset, uint32_t value)
{
    base[offset] = value;
    __sync_synchronize();      /* không cho CPU đổi thứ tự truy cập */
}

static inline uint32_t read_reg(volatile uint32_t *base, uint32_t offset)
{
    uint32_t value = base[offset];
    __sync_synchronize();
    return value;
}

/* ================================================================
 * Trạng thái đầu BẤT KỲ: CPU tính sẵn e_in rồi nạp thẳng.
 *
 *   e : 2*n*(n-1) số Q2.30, thứ tự q = 1..n-1, i = 0..2q-1, X rồi Y
 *       i = 2p + (chữ mở là Y),  chuỗi = A(p) Z..Z B(q)
 *   z : <Z_q>, n số Q2.30, đọc lại ở REG_UPPER + REG_TABLE(q, SEL_PASS)
 *
 * Phải nạp đủ. Sau hàm này IP ở READ, đọc như khi dùng mảng PE.
 * ================================================================ */
static inline void ein_load_direct(volatile uint32_t *ip, uint32_t n,
                                   const int32_t *e, const int32_t *z)
{
    uint32_t q, i, y;

    write_reg(ip, REG_LOAD_OFFSET, 1U);
    write_reg(ip, REG_N_OFFSET, n);
    for (q = 0; q < n; q++) {
        for (i = 0; i < 2U * q; i++)
            for (y = 0; y < 2U; y++)
                write_reg(ip, REG_UPPER + REG_E(0, q, i, y), (uint32_t)*e++);
        write_reg(ip, REG_TABLE(q, SEL_PASS), (uint32_t)z[q]);
    }
    write_reg(ip, REG_DIRECT_OFFSET, 1U);
}

#endif
