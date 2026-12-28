# milymake

Công cụ hỗ trợ biên dịch tăng dần (incremental build) đơn giản viết bằng C trên Linux, giúp bỏ qua các file chưa thay đổi và tùy chỉnh giai đoạn biên dịch (`-E`, `-S`, `-c`) cho từng file hoặc toàn bộ project.

> **Bối cảnh:** Đây là dự án đầu tay của mình sau khi hoàn thành phần thực hành [g++_linker_library_make&cmake](https://github.com/cookiecaty/C-_labs/tree/main/g%2B%2B_linker_library_make%26cmake). Mục tiêu chính là rèn luyện cách tổ chức, liên kết thư viện trong dự án C/C++ thực tế và chuyển dần tư duy từ lập trình thi đấu sang lập trình hệ thống.

---

## Mục tiêu & Phạm vi

- **Bài toán:** Khi biên dịch lại project C/C++ nhiều lần, việc build lại toàn bộ file chưa sửa đổi gây tốn thời gian; đồng thời muốn chủ động dừng ở từng giai đoạn tiền xử lý, assembly hoặc object file.
- **Môi trường hỗ trợ:** Linux (sử dụng `exiftool` và shell POSIX). Chưa kiểm thử trên Windows.
- **Phân chia thành phần:**
  - **Core (`milymake.c`):** Do mình tự thiết kế luồng xử lý, đọc cấu hình và tích hợp các module.
  - **Thư viện hỗ trợ (`library/`):** Sử dụng ChatGPT để tạo 2 module `Hash` (bảng băm lưu cache) và `ModifyCommand` (sinh lệnh compiler an toàn).

---

## Kiến trúc & Luồng hoạt động

```text
[file compile] ──► milymake.c (parse config)
                       │
                       ▼
           exiftool -FileModifyDate ──► [file metadata]
                                              │
                                              ▼
      [hash_dump.txt] ◄──► gptHash (FNV-1a 64-bit, tra cứu O(1))
                                              │
                          (chỉ giữ lại file mới hoặc đã đổi mtime)
                                              ▼
                       gptModify ──► sinh lệnh gcc/g++ ──► system()
                                                               │
                                                               ▼
                                                   cập nhật [hash_dump.txt]
```

1. **Đọc cấu hình:** `milymake.c` đọc toàn bộ cú pháp trong file `compile` và tách thành compiler, compiler options, mode, stage và danh sách file nguồn.
2. **Nạp cache:** Tải bảng băm lưu thời điểm chỉnh sửa cũ từ `hash_dump.txt` (nếu có). Bảng băm dùng hàm băm **FNV-1a 64-bit** với độ phức tạp tra cứu trung bình $O(1)$ (tệ nhất $O(n)$).
3. **Kiểm tra thay đổi:** Gọi `exiftool -FileModifyDate` cho từng file nguồn, ghi tạm ra file `metadata`, sau đó so sánh thời gian chỉnh sửa hiện tại với giá trị trong bảng băm.
4. **Biên dịch tăng dần:** Chỉ những file chưa có trong cache hoặc có thời gian chỉnh sửa khác trước mới được đưa vào `CCConfig` (thư viện `gptModify`) để sinh lệnh shell (tự động bọc dấu nháy đơn chống lỗi khoảng trắng) và thực thi.
5. **Lưu trạng thái:** Sau khi chạy lệnh, cập nhật lại bảng băm ra `hash_dump.txt` cho lần build kế tiếp.

---

## Cài đặt & Chạy thử

### 1. Yêu cầu môi trường

Cài đặt `gcc` và `exiftool` trên Ubuntu/Debian:

```bash
sudo apt update
sudo apt install gcc exiftool
```

### 2. Biên dịch `milymake`

```bash
gcc milymake.c ./library/Hash/gptHash.c ./library/ModifyCommand/gptModify.c -o milymake
```

### 3. Tạo file `compile` và chạy

Tạo file tên `compile` cùng thư mục với file thực thi `milymake` (như cấu trúc bên dưới), điền lệnh theo cú pháp ở mục tiếp theo rồi chạy:

![Cấu trúc thư mục minh họa](images/image.png)

```bash
./milymake
```

**Kết quả log mẫu:**

```text
file: a.c se bi td
file: b.c se bi td
```

Log trên báo hiệu `a.c` và `b.c` chưa có trong `hash_dump.txt` hoặc vừa bị chỉnh sửa nên sẽ được biên dịch lại. Nếu chạy lại `./milymake` ngay sau đó mà không sửa file, chương trình sẽ bỏ qua các file này.

> *Lưu ý: Các file `a.c`, `b.c`, `b.h` trong repo chỉ dùng để test nhanh, bạn có thể xóa đi mà không ảnh hưởng đến chương trình.*

---

## Cú pháp file `compile`

Cấu trúc tổng quát:

```text
<compiler> [options...] [mode] [stage] <file_1> [stage_1] <file_2> [stage_2] ...
```

### Bảng tham số

| Trường | Bắt buộc | Mặc định | Ghi chú |
| :--- | :---: | :--- | :--- |
| **Compiler** | Có | — | Chỉ hỗ trợ `gcc` hoặc `g++` |
| **Options** | Không | Rỗng | Các cờ như `-O2`, `-std=c11`, `-Wall`, `-Wextra`, `-Werror` |
| **Mode** | Không | `none` | Chọn một trong ba chế độ: `none`, `all`, `alone` |
| **Stage** | Tùy mode | Xem bên dưới | `-E` (`.i`/`.ii`), `-S` (`.s`), `-c` (`.o`) |
| **Danh sách file** | Có | — | Ít nhất 1 file (tối đa `5007` file, mỗi đường dẫn tối đa `60` ký tự) |

### Chi tiết 3 chế độ (Mode)

#### 1. `none` — Biên dịch và link bình thường (mặc định)

```text
gcc -O2 -std=c11 none src/main.c src/math.c src/utils.c
```

- Biên dịch các file thay đổi và để GCC tự thực hiện linking.
- Không cần ghi `-E`, `-S`, `-c` (có thể bỏ luôn từ khóa `none`).

#### 2. `all` — Áp dụng cùng một stage cho mọi file

```text
gcc -O2 -std=c11 all src/main.c src/math.c src/utils.c -S
```

*(Hoặc đặt stage ngay sau `all`: `gcc -O2 -std=c11 all -S src/main.c src/math.c`)*

| Stage | Giai đoạn | File đầu ra |
| :---: | :--- | :--- |
| `-E` | Tiền xử lý (Preprocessing) | `.i` (C) / `.ii` (C++) |
| `-S` | Biên dịch sang Assembly | `.s` |
| `-c` | Tạo file đối tượng (Object file) | `.o` |

#### 3. `alone` — Chỉ định stage riêng cho từng file

```text
gcc -O2 -std=c11 alone src/main.c -E src/math.c -S src/utils.c -c
```

- Quy tắc: đặt `-E`, `-S` hoặc `-c` **ngay sau** file cần áp dụng.
- Nếu bỏ trống stage sau một file, `gptModify` sẽ tự động dùng `-c`.
- Hỗ trợ biên dịch tiếp từ các file trung gian (ví dụ biên dịch tiếp từ file `.i` sang `.s` hoặc `.o`).

**Ví dụ với `g++`:**

```text
g++ -O2 -std=c++20 alone src/main.cpp -c src/math.cpp -S
```

---

## Cấu trúc thư viện hỗ trợ

- **`library/Hash/gptHash.{c,h}`:** Bảng băm lấy cảm hứng từ `std::unordered_map`, dùng hàm băm FNV-1a 64-bit, tự động mở rộng khi hệ số tải vượt ~0.75, hỗ trợ lưu/tải dạng TSV (`hash_dump.txt`).
- **`library/ModifyCommand/gptModify.{c,h}`:** Quản lý struct `CCConfig`, kiểm tra tính hợp lệ của cờ/stage và ghép chuỗi lệnh shell an toàn cho `gcc`/`g++`.

---

## Hạn chế hiện tại

- **Chỉ theo dõi thời gian chỉnh sửa (`mtime`) của file nguồn:**
  - Nếu bạn đổi stage (ví dụ từ `-E` sang `-S`) nhưng không sửa hay lưu lại file nguồn, `milymake` sẽ không biên dịch lại vì `mtime` không đổi.
  - Nếu bạn xen kẽ biên dịch thủ công bên ngoài với `milymake`, cache trong `hash_dump.txt` có thể không còn khớp với file đầu ra thực tế.
  - Chưa theo dõi phụ thuộc file header (`.h`): sửa `b.h` sẽ không tự động kích hoạt biên dịch lại `b.c` nếu `b.c` không được lưu lại.
- **Phụ thuộc `exiftool` qua `system()`:** Mỗi file phải gọi một tiến trình `exiftool` riêng, chưa tối ưu tốc độ bằng việc gọi trực tiếp syscall `stat()` của Linux.

*(Tóm lại: dự án này rất tốt để hiểu bản chất build system, còn làm dự án lớn thì CMake vẫn là chân lý.)*