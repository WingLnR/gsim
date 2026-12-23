# Systolic array 4x4 tính e_in

`e_in[j] = tích theo q của T_q[x_j[q], z_j[q]]`

**Trạng thái:** phần C++ đã biên dịch và chạy. Phần RTL và testbench chưa được biên dịch hay mô phỏng, nên hãy chạy testbench ở Bước 3 trước khi tổng hợp.

## 1. Cấu trúc

| File | Vai trò | Tương ứng trong template |
|---|---|---|
| `RTL/SA_Core.v` | Top, nối các khối | `H_Function_Core` |
| `RTL/SA_Arbiter.v` | Giải mã địa chỉ đọc/ghi | `H_Arbiter` |
| `RTL/SA_FSM_CTRL.v` | IDLE → LOAD → EXEC → READ | `H_FSM_CTRL` |
| `RTL/SA_Input_Memory.v` | 4 bank chuỗi Pauli, bảng T, K | `H_Input_Memory` |
| `RTL/SA_Datapath.v` | Làm lệch dữ liệu vào, phát beat, báo done | `H_Datapath` |
| `RTL/SA_PEA.v`, `RTL/SA_PE.v` | Mảng 4x4 và một PE | (mới) |
| `RTL/SA_Output_Memory.v` | 4 bank kết quả | `H_Output_Memory` |
| `TB/TB_SA_Core.v` | So DUT với golden | `TB_H_Function_Core` |
| `C_Modeling/sa_sim.cpp` | Mô phỏng từng chu kỳ, tạo golden | C model |

So với hình CGLA: bỏ LSU, Instruction Memory và Row Connection. PE chỉ nối với PE kế bên. Chưa có AXI-Lite wrapper; giao tiếp dừng ở Arbiter như template.

## 2. Cách mảng hoạt động

- **Hàng r = qubit r**, **cột c = chuỗi Pauli** `j = 4*b + c` (b là beat).
- Bảng T_q = {Z, X, Y} đi từ **Tây sang Đông**, rồi nằm lại trong PE.
- Tích tạm cùng các bit x, z đi từ **Bắc xuống Nam**, mỗi PE nhân thêm một qubit.
- Cột c trễ c chu kỳ, hàng r trễ r chu kỳ, nên T đến PE(r,c) đúng một chu kỳ trước chuỗi đầu tiên. Không cần pha nạp T riêng.
- PE(r,c) xử lý chuỗi j ở chu kỳ `t = b + c + r + 1`.
- Từ START đến READ: `ceil(K/4) + 9` chu kỳ (K = 256 là 73 chu kỳ).

PE:

```
sel = I: 1.0 | Z: t_z | X: t_x | Y: t_y      chọn bằng {x[0], z[0]}
p_o <= (p_i * sel + 0.5 LSB) >>> FRAC_W
x_o <= x_i >> 1 ; z_o <= z_i >> 1            hàng dưới luôn đọc bit 0
```

Số dùng Q2.14 (`DATA_W = 16`, `FRAC_W = 14`).

## 3. Bản đồ địa chỉ

| Ghi | Nội dung |
|---|---|
| `0x000`–`0x0FF` | Chuỗi Pauli j: `data[3:0]` = x, `data[19:16]` = z |
| `0x100 + 4*q + code` | T của qubit q, code 1 = Z, 2 = X, 3 = Y |
| `0x110` | K, từ 1 đến 256 |
| `0x111` / `0x112` / `0x113` | LOAD / START / STOP, ghi 1 (START có `data[1]` = ACCUM) |

| Đọc | Nội dung |
|---|---|
| `0x000`–`0x0FF` | e_in[j], mở rộng dấu thành 32 bit |
| `0x100` | READ_READY ở bit 0 |

Trình tự: LOAD → ghi T, chuỗi Pauli, K → START → chờ READ_READY = 1 → đọc e_in → STOP.

- Dữ liệu chỉ được nhận trong trạng thái LOAD.
- Chuỗi Pauli và K được giữ lại sau START. Bảng T phải ghi lại đủ 12 giá trị cho mỗi lần chạy, nếu thiếu thì START bị bỏ qua.
- **N < 4:** đặt x = z = 0 ở qubit thừa, vẫn phải ghi T của nó (ghi 0).
- **N > 4:** chạy nhiều lượt, mỗi lượt 4 qubit. Lượt đầu START = `1`, các lượt sau START = `3` (ACCUM) để nhân tiếp vào e_in của lượt trước.

## 4. Các bước hiện thực

**Bước 1. Xem dữ liệu chạy trong mạch**

```
cd C_Modeling
g++ -O2 -std=c++11 -o sa_sim sa_sim.cpp
./sa_sim demo_4q.txt --step   # 4 qubit, bấm Enter để đi từng chu kỳ
./sa_sim demo_4q.txt          # in hết một lần
./sa_sim demo_8q.txt          # 8 qubit, 2 lượt
./sa_sim --dla 10             # sinh 190 chuỗi Ising 10 qubit -> demo_dla_10q.txt
./sa_sim demo_dla_10q.txt     # 10 qubit, 3 lượt
```

File demo gồm: N, rồi N dòng `theta phi` (độ, qubit 0 trước), rồi các chuỗi Pauli. Ký tự trái nhất là qubit N-1. `trace_4q.txt` là kết quả in sẵn của `demo_4q.txt`.

**Bước 2. Tạo vector cho testbench** (đã có sẵn, chỉ chạy lại khi đổi `DATA_W`/`FRAC_W`)

```
./sa_sim --gen                # input_vectors.txt + golden_output.txt
```

Đổi định dạng số thì biên dịch với `-DDATA_W=.. -DFRAC_W=..` và đổi hai tham số cùng tên trong testbench.

**Bước 3. Mô phỏng RTL**

Vivado: thêm `RTL/*.v` làm Design Source và `TB/TB_SA_Core.v` làm Simulation Source. Sửa `INPUT_VECTOR_FILE`, `GOLDEN_OUTPUT_FILE` trong testbench thành đường dẫn tuyệt đối, chạy Behavioral Simulation rồi bấm **Run All** (mặc định 1000 ns không đủ).

Icarus Verilog:

```
cd TB
iverilog -g2001 -o tb.out TB_SA_Core.v ../RTL/*.v
vvp tb.out
```

Kết quả mong đợi: 27 testcase, `RESULT : ALL TESTS PASSED`.

**Bước 4. Nếu có testcase sai**

So waveform với trace C++. Chu kỳ `t = 0` trong trace là chu kỳ đầu tiên `u_SA_Datapath.run_r = 1`. Giá trị bên phải dấu `->` trong ô (r,c) là `p_r` của PE đó ở chu kỳ sau.

**Bước 5. Tổng hợp**

Đặt `SA_Core` làm top. Mảng có 16 bộ nhân 16x16. Đường dài nhất nhiều khả năng là mux + nhân + làm tròn trong PE. Nếu không đạt tần số, thêm một tầng thanh ghi sau bộ nhân; khi đó phải tăng độ trễ theo hàng của T và `DONE_LAT` tương ứng.
