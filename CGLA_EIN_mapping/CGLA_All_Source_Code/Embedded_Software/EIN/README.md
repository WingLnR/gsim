# EIN của g-sim trên CGLA 4x4

`e_in[j] = <b| s_j·P(x_j, z_j) |b>`: bằng 0 nếu `x_j != 0`, ngược lại bằng `±1.0f` với dấu = `s_j ^ parity(z_j & b)`.
RTL, ISA và API `EX/LW/SW` của template giữ nguyên. Chỉ dùng LW, SW, ADD, DEC, AND, XOR.

## Hai đẳng thức thay cho dịch bit và so sánh

ISA không có dịch bit, nhân hay so sánh, nên:

1. **Xoá về 0 khi x != 0:** `V & (x - 1)`. Với x = 0 thì `x-1 = FFFFFFFF` nên giữ V. Với `1 <= x <= 2^23`, các bit 31..23 của `x-1` bằng 0, mà ±1.0f chỉ có bit ở 31..23, nên ra đúng 0.
2. **XOR hai bit bằng một phép ADD:** nếu các bit giữa p và q bằng 0 thì bit q của `w + 2^q - 2^p` là `w[q] ^ w[p]`. Host đặt các bit của z cách nhau một bit trống, bit cuối ở vị trí 31, nên một ADD gộp mọi cặp cùng lúc. Sau `S = ceil(log2 n)` tầng ADD + AND, parity nằm sẵn ở bit dấu.

## MAP_ZERO: trạng thái |0…0> như g-sim.py (tự chọn khi b = 0)

Một frame (8 chu kỳ) tính 4 phần tử, mỗi cột một làn. Hằng số 1.0 chỉ nạp một lần rồi đi vòng ring.

| Hàng | PE(r,k), k = 0..3 | D1 | D2 |
|---|---|---|---|
| 0 | `LW x_j` | 1.0 (từ hàng 3) | x |
| 1 | `EX DEC` | x − 1 | 1.0 |
| 2 | `EX AND` | e_in[j] | 1.0 |
| 3 | `SW` | e_in[j] | 1.0, qua RC0 về hàng 0 |

Số lệnh: `8·(1 + ceil(D/4))`. Giới hạn N <= 23, D <= 508 mỗi lượt nạp.

## MAP_BASIS: trạng thái |b> bất kỳ

Cột 0..2 là 3 làn dữ liệu. Cột 3 nạp hằng số cho hàng kế tiếp, RC phát hằng số đó cho cả 3 làn.
Một nhóm 3 phần tử chiếm `7 + 2S` hàng (N=5: 13, N=10: 15). Các nhóm nối tiếp nhau, không căn theo frame.

| Bước | Cột 0..2 | Cột 3 |
|---|---|---|
| 0 | `LW z` (đã giãn bit) | `LW B` |
| 1 | `AND B` | `LW M_1` |
| 2i, 2i+1 (i = 1..S) | `ADD M_i`, `AND K_i` | `LW K_i`, `LW M_{i+1}` (tầng cuối: `LW 1.0`) |
| 2S+2 | `XOR 1.0`, được V = ±1.0f | – |
| 2S+3 | `LW x` (D1 = V) | – |
| 2S+4 | `DEC x` (D2 = V) | – |
| 2S+5 | `AND` | – |
| 2S+6 | `SW e_in[j]` | – |

Giới hạn N <= 16. Nếu DLA có phần tử đường chéo mang hệ số −1, dấu đó được ghép thành một "qubit" phụ luôn bằng 1, khi đó N <= 15.

## Kết quả (RTL, Icarus 12)

| DLA (từ `qp.lie_closure`) | b | Mapping | Lượt nạp | EXEC (chu kỳ) | Sai |
|---|---|---|---|---|---|
| N=5, D=45 | 0 | ZERO | 1 | 106 | 0 |
| N=5, D=45 | 0x15 | BASIS | 1 | 394 | 0 |
| N=10, D=190 | 0 | ZERO | 1 | 394 | 0 |
| N=10, D=190 | 0x2A5 | BASIS | 2 | 1932 | 0 |
| N=18, D=630 | 0 | ZERO | 2 | 1284 | 0 |

- EXEC chỉ tính lúc chạy, không tính thời gian nạp lệnh và dữ liệu.
- Với b = 0, kết quả ARMSIL còn được so với `e_in` tính bằng công thức trace của g-sim.py (cột cuối trong `dla/*.txt`).
- `random_test.py`: mask ngẫu nhiên N = 1..16, có hệ số −1, chạy cả ARMSIL lẫn RTL: PASS.
- Cấy lỗi: đổi một giá trị golden thì báo 1 lỗi; đổi DEC thành INC trong lệnh thì báo 5 lỗi.
- So với lõi EIN riêng trong project (194 chu kỳ cho N=10, D=190), CGLA này chậm hơn khoảng 2 lần với |0…0> và 10 lần với |b>, vì mỗi chu kỳ chỉ một hàng PE hoặc một RC hoạt động.

## Chạy

```
sh ARMSIL.sh    dla/TFIM_N10.txt            # mô phỏng C, |0..0>
sh ARMSIL.sh    dla/TFIM_N10.txt 2A5        # |b>, b viết dạng hex, bit n = qubit n
sh RTL_SIM.sh   dla/TFIM_N10.txt 2A5        # sinh hex rồi chạy RTL (cần iverilog)
sh ARMZYNQ.sh                               # build cho FPGA; CGLA_RUN_HW=1 để chạy
python3 export_dla.py 12 > dla/TFIM_N12.txt # DLA khác (cần pennylane)
```

Mỗi lượt nạp nằm trong `tileK/`, gồm `Instruction_File.hex`, `Data_File.hex`, `Golden_File.hex`, `Mapping_File.txt`.
Vivado: dùng `tb/TB_CGLA_EIN_Core.v`, truyền `+DIR=<đường dẫn tới EIN>` và `+TILES=<số tile>`.

## Giới hạn

- Chưa chạy trên FPGA; ARMZYNQ mới chỉ build được.
- Trạng thái tích Bloch tổng quát chưa map được trên template này, vì ALU không có nhân float32. Muốn làm cần thêm lệnh vào opcode trống C–F.
- `Compiler_Driver/CGLAlib.c` đổi một dòng: bộ đệm text `g_mapping` từ 64 KB lên 256 KB, vì bản gốc cắt cụt `Mapping_File.txt` mà không báo.
