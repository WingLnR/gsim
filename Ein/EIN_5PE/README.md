# Mảng 5 PE chạy vòng, tối đa 10 qubit

```
e = open[p] * pass[p+1] * ... * pass[q-1] * close[q]        (p < q)

mở q0 -> mux -> PE1 -> PE2 -> PE3 -> PE4 -> PE5 -> FIFO -+
          ^                                              |
          +----------------------------------------------+
```

**Trạng thái:** RTL đã mô phỏng bằng Icarus Verilog: 44/44 testcase khớp từng bit và đúng số chu kỳ với mô hình C++, ở cả 32 bit và 16 bit. Yosys đọc được thiết kế, không có latch, đếm ra 15 bộ nhân. Chưa chạy Vivado nên chưa có số liệu tần số.

Tổng hợp thử bằng Yosys cho Xilinx 7-series (Vivado có thể cho số khác):

| | 32 bit | 16 bit |
|---|---|---|
| Block RAM | 5 RAMB36 | 5 RAMB18 |
| DSP48E1 | 60 | 15 |
| Flip-flop | 2330 | 1258 |

Số mặc định là 32 bit, dạng Q2.30 (1.0 = `0x40000000`).

## 0. So với template

| Template | Bản e_in | Khác gì |
|---|---|---|
| `H_Function_Core` | `EIN_Core` | cùng các cổng; địa chỉ ghi 9 bit, đọc 12 bit |
| `H_Arbiter` | `EIN_Arbiter` | dữ liệu vẫn đi Input Memory → Arbiter → Datapath → Arbiter → Output Memory → Arbiter |
| `H_FSM_CTRL` | `EIN_FSM_CTRL` | cùng 4 trạng thái; thêm `LOAD_ready_o`; `write_output_o` lên 1 suốt EXEC vì kết quả ra liên tục |
| `H_Input_Memory` | `EIN_Input_Memory` | a..f thành X, Y, Z của từng qubit (5 thanh ghi) và n |
| `H_Datapath` | `EIN_Datapath`, `EIN_PE`, `EIN_Opener`, `EIN_FIFO` | phép tính h thành mảng 5 PE tính e_in |
| `H_Output_Memory` | `EIN_Output_Memory` | một thanh ghi h thành 5 bank chứa e_in |
| `TB_H_Function_Core` | `TB_EIN_Core` | so e_in với golden từ C, kiểm thêm số chu kỳ và việc ghi sai trạng thái |

## 1. Chức năng từng khối

| Khối | File | Chức năng |
|---|---|---|
| Core | `EIN_Core.v` | Nối các khối |
| Arbiter | `EIN_Arbiter.v` | Giải mã địa chỉ: host ghi bảng, ra lệnh, đọc kết quả |
| CTRL | `EIN_FSM_CTRL.v` | IDLE → LOAD → EXEC → READ |
| Bảng T | `EIN_Input_Memory.v` | 5 số cho mỗi qubit, và n |
| Datapath | `EIN_Datapath.v` | Nối opener, mux, 5 PE, FIFO; bắt đầu vòng 2 đúng lúc |
| Mở q0 | `EIN_Opener.v` | Phát X, Y của qubit 0 (thêm Z nếu EXT = 1), không có bộ nhân |
| PE1..PE5 | `EIN_PE.v` | 3 phép nhân mỗi chu kỳ, mở chuỗi mới, đổi vai |
| FIFO | `EIN_FIFO.v` | Giữ S từ PE5 chờ PE1 rảnh; 8 ô, dùng nhiều nhất 6 |
| Bank | `EIN_Output_Memory.v` | Chứa 5 bank, mỗi PE một bank kết quả |
| Một bank | `EIN_BRAM_Bank.v` | Block RAM 128 ô × 64 bit, ghi cổng A, đọc cổng B (`ram_style = "block"`) |

## 2. Lịch chạy

- **Vòng 1:** PE j làm qubit j. S thứ i vào PE j ở chu kỳ `t = j + i`.
- **Vòng 2:** PE j làm qubit j + 5. S thứ i vào PE j ở chu kỳ `t = T2 - 1 + j + i`, với `T2 = max(7, 2n - 9 + EXT)`.
- T2 được chọn sao cho S của vòng 2 tới PE nào thì PE đó vừa xong vai đầu.
- n ≤ 6 thì chỉ có vòng 1, không dùng FIFO.

| n | 4 | 6 | 7 | 8 | 9 | 10 |
|---|---|---|---|---|---|---|
| Chu kỳ, EXT = 0 | 11 | 17 | 21 | 24 | 29 | 34 |
| Chu kỳ, EXT = 1 | 12 | 18 | 22 | 26 | 31 | 36 |

Tính từ START đến READ, chưa gồm thời gian nạp bảng và đọc kết quả.

## 3. Chọn mô hình

| Mô hình | Tên trong simulator | open | close | pass | START |
|---|---|---|---|---|---|
| XX, Z | `xxz` | X, Y | X, Y | Z | `1` |
| XX, YY, Z | `xxyyz` | X, Y | X, Y | Z | `1` |
| XX, YY | `xxyy` | X, Y | X, Y | Z | `1`, bỏ kết quả thừa |
| XX, Z, X ở qubit 0 | `xxzx0` | X, Y | X, Y | Z | `3` (EXT) |
| XX vòng kín, Z, lượt 0 | `ring` | X, Y | X, Y | Z | `1` |
| XX vòng kín, Z, lượt 1 | `ring` | X, Y nhân các Z của qubit 0..q-1 | X, Y nhân các Z của qubit q+1..n-1 | 1.0 | `5` (BANK 1) |

X, Y, Z ở đây là ⟨X⟩ = sinθ·cosφ, ⟨Y⟩ = sinθ·sinφ, ⟨Z⟩ = cosθ. Host tính sẵn rồi đổi sang Q2.30 bằng `round(giá trị * 2^30)`.

Các chuỗi không qua bộ nhân: `Z` đơn, `X0`, `Y0` đọc lại từ bảng (vùng `0x800`). Ở lượt 1 của vòng kín, n chuỗi `Z..I..Z` do host tính.

## 4. Bản đồ địa chỉ (giống bản 1D 10 PE)

| Ghi | Nội dung |
|---|---|
| `0x000 + 8*q + sel` | sel 0 open_x, 1 open_y, 2 close_x, 3 close_y, 4 pass, 5 ghi cả open_x và close_x, 6 ghi cả open_y và close_y |
| `0x100` | N, từ 2 đến 10 |
| `0x101` / `0x102` / `0x103` | LOAD / START / STOP, bit 0 = 1. START có thêm bit 1 = EXT, bit 2 = BANK |

| Đọc | Nội dung |
|---|---|
| `bank<<10 \| q<<6 \| i<<1 \| y` | chuỗi đóng ở qubit q, S thứ i, y = 0 là X, y = 1 là Y |
| `0x800 + 8*q + sel` | đọc lại bảng, sel 0..4 |
| `0xC00` | READ_READY ở bit 0 |

S thứ i do qubit p mở với chữ A: `i = 2*p + (A == Y)`. Khi EXT = 1: i = 0, 1, 2 là X0, Y0, Z0; với p ≥ 1 thì `i = 2*p + 1 + (A == Y)`.

Trình tự: LOAD → ghi N và bảng → START → chờ READ_READY = 1 → đọc → STOP. Mỗi lần chạy phải ghi lại đủ bảng của n qubit, nếu thiếu thì START bị bỏ qua.

## 5. Chạy

```
cd C_Modeling
g++ -O2 -std=c++11 -o ein_sim ein_sim.cpp
./ein_sim xxz 10 --step                 # bấm Enter để đi từng chu kỳ
./ein_sim ring 8                        # mô hình khác, in hết một lần
./ein_sim xxz 10 --state my_state.txt   # mỗi dòng: theta phi (độ), qubit 0 trước
```

```
cd TB
iverilog -g2001 -o tb.out TB_EIN_Core.v ../RTL/*.v
vvp tb.out
```

Với Vivado: thêm `RTL/*.v` và `TB/TB_EIN_Core.v`, sửa hai đường dẫn vector trong testbench thành đường dẫn tuyệt đối, rồi bấm Run All.

## 6. Dùng số 16 bit (Q2.14)

Ít tốn DSP hơn, sai số cỡ 10^-4 thay vì 10^-9.

```
cd C_Modeling
g++ -O2 -std=c++11 -DDATA_BITS=16 -o ein_sim16 ein_sim.cpp
./ein_sim16 --gen         # ghi đè input_vectors.txt và golden_output.txt
cd ../TB
iverilog -g2001 -Ptb_EIN_Core.DATA_W=16 -Ptb_EIN_Core.FRAC_W=14 -o tb.out TB_EIN_Core.v ../RTL/*.v
vvp tb.out
```

Với Vivado: đặt `DATA_W = 16`, `FRAC_W = 14` trong testbench và `EIN_Core`.

## 7. IP AXI-Lite

`AXI_IP/` bọc `EIN_Core` thành AXI4-Lite Slave, theo mẫu IP của Vivado:

```
CPU --AXI-Lite--> EIN_Acceleration_IP_v1_0 -> ..._S00_AXI -> EIN_Core -> EIN_Arbiter -> ...
```

Địa chỉ byte = địa chỉ ở mục 4 nhân 4. Vùng địa chỉ cần 16 KB (14 bit).

| Địa chỉ byte | Ghi | Đọc |
|---|---|---|
| `0x0000 + 32*q + 4*sel` | bảng của qubit q | |
| `0x0400` | N | |
| `0x0404` / `0x0408` / `0x040C` | LOAD / START / STOP | |
| `0x0000 + 4*(bank<<10 \| q<<6 \| i<<1 \| y)` | | e_in |
| `0x2000 + 32*q + 4*sel` | | đọc lại bảng |
| `0x3000` | | READ_READY |

Địa chỉ ghi và đọc là hai bản đồ riêng: ghi vào `0x0000` là bảng của qubit 0, đọc `0x0000` là vùng kết quả.

**Khác với mẫu `H_Acceleration_IP`:**

- `RVALID` chỉ lên khi dữ liệu đã có, và `RDATA` giữ nguyên tới khi `RREADY` lên. Ở mẫu, `RVALID` lên sớm 1 chu kỳ và dữ liệu chỉ có trong 1 chu kỳ, nên master bật sẵn `RREADY` sẽ đọc ra 0.
- Không nhận yêu cầu đọc mới khi lần đọc trước chưa xong.
- Ghi không đủ 4 byte (`WSTRB` khác `1111`) thì bỏ qua và trả `SLVERR`.
- ILA tắt mặc định. Muốn dùng: tạo IP tên `ila_debug` với 6 probe rộng 1, 32, 9, 1, 12, 32 bit, rồi bỏ dấu `//` trước dòng `` `define EIN_USE_ILA `` ở cuối `EIN_Acceleration_IP_v1_0_S00_AXI.v`.

Mô phỏng (cùng 44 testcase, nhưng đi qua AXI-Lite):

```
cd TB
iverilog -g2001 -o tb_axi.out TB_EIN_AXI.v ../AXI_IP/*.v ../RTL/*.v
vvp tb_axi.out
```

## 8. Chạy trên KR260 (Linux)

`SW/` có chương trình kiểm tra `main.c` và script nạp bitstream. Không cần Vitis hay file `.xsa`, chỉ cần file `.bit`.

1. Chép cả thư mục `EIN_5PE` lên board, và chép file `.bit` vào `EIN_5PE/SW`.
2. Chạy:
   ```
   cd EIN_5PE/SW
   sudo ./load_bitstream.sh
   gcc -O2 -Wall -o ein_test main.c
   sudo ./ein_test
   ```

Kết quả đúng: 44 testcase, `RESULT : ALL TESTS PASSED`. `main.c` đã chạy thử với RTL qua AXI trong mô phỏng, chưa chạy trên board.

Lưu ý:

- `EIN_IP_BASE_ADDR` trong `main.c` phải giống Address Editor (mặc định `0xA0000000`).
- Chỉ chạy `ein_test` sau khi nạp bitstream thành công. Đọc địa chỉ không có IP có thể làm treo board.
- **Clock:** nạp riêng file `.bit` không đổi tần số PL; `pl_clk0` do Linux trên board đặt sẵn. Xem tần số thật bằng:
  ```
  sudo grep pl0 /sys/kernel/debug/clk/clk_summary
  ```
  Đặt PL0 trong Vivado đúng bằng tần số này, và WNS phải ≥ 0 ở tần số đó.
- Vector đi kèm là 32 bit (Q2.30), nên IP phải để `DATA_W = 32`, `FRAC_W = 30`.
