# C utilities: `compile_command` và `hash_table`

Thư mục này có hai thư viện C độc lập:

- **`compile_command.h/.c`**: đọc cấu hình biên dịch và chuyển cấu hình đó thành một shell command để chương trình gọi bằng `system()`.
- **`hash_table.h/.c`**: lưu các cặp `key` – `value` trong hash table, tra cứu key, so sánh value và xuất toàn bộ bảng ra file hoặc stream.

Hai thư viện không phụ thuộc vào nhau. Bạn có thể sử dụng riêng từng thư viện hoặc include cả hai trong cùng một chương trình.

---

## 1. Thư viện `compile_command`

### 1.1. Cấu trúc cấu hình

Nội dung `compile.txt` có dạng tổng quát:

```text
[gcc/g++] [-O...] [-std=...] [all/alone/none] file1 [stage] file2 [stage] ...
```

Các thành phần:

- `gcc` hoặc `g++`: compiler được gọi.
- `-O...`: tùy chọn optimization, ví dụ `-O0`, `-O2`, `-O3`.
- `-std=...`: chuẩn ngôn ngữ, ví dụ `-std=c11`, `-std=c++20`.
- `all`, `alone`, `none`: chế độ xử lý. Có thể bỏ qua mode; mặc định là `none`.
- `-E`, `-S`, `-c`: giai đoạn đầu ra.

Các option `-O...` và `-std=...` phải đặt trước mode và danh sách file. Bộ phân tích hiện tại chỉ nhận hai nhóm option này; các option như `-Wall`, `-I`, `-L`, `-l` chưa được hỗ trợ.

### 1.2. Các chế độ

#### Không ghi mode hoặc dùng `none`

Ví dụ:

```text
gcc -O2 -std=c11 src/main.c src/math.c
```

Thư viện tạo một command gọi compiler một lần với toàn bộ source file. GCC/G++ sẽ compile và link theo hành vi mặc định, thường tạo executable `a.out`.

Mode này không nhận `-E`, `-S` hoặc `-c` trong danh sách file.

#### `all`

Ví dụ:

```text
gcc -O2 -std=c11 all src/main.c src/math.c -S
```

Tất cả file được xử lý ở cùng một stage. Stage có thể xuất hiện sau từ `all` hoặc ở cuối danh sách; chỉ được có một stage chung.

Các stage:

| Stage | Ý nghĩa | Phần mở rộng output |
|---|---|---|
| `-E` | Tiền xử lý | `.i` hoặc `.ii` |
| `-S` | Biên dịch sang assembly | `.s` |
| `-c` | Tạo object file | `.o` |

Thư viện tạo một lệnh compiler cho mỗi source file và nối các lệnh bằng `&&`. Nếu một lệnh thất bại, các lệnh phía sau sẽ không chạy.

#### `alone`

Ví dụ:

```text
g++ -O2 -std=c++20 alone src/main.cpp -E src/math.cpp -S src/test.cpp -c
```

Stage đặt ngay sau file mà nó áp dụng. File không có stage phía sau mặc định dùng `-c`.

Mỗi source file được xử lý bằng một command riêng; các command được nối bằng `&&`.

### 1.3. Quy tắc tên file đầu ra

Output được đặt cạnh source file và giữ nguyên đường dẫn, chỉ thay phần mở rộng:

```text
src/main.c   + -E  -> src/main.i
src/main.cpp + -E  -> src/main.ii
src/main.c   + -S  -> src/main.s
src/main.c   + -c  -> src/main.o
```

Trong implementation hiện tại, khi compiler là `g++`, file `-E` được đặt phần mở rộng `.ii`; với `gcc`, output `-E` dùng `.ii` cho source có đuôi C++ (`.cpp`, `.cc`, `.cxx`, `.C`, `.c++`) và `.i` cho các source còn lại.

### 1.4. API

Header công khai có hai hàm:

```c
int cc_build_command(
    const char *input,
    char *command,
    size_t commandSize,
    char *error,
    size_t errorSize
);

int cc_build_command_from_file(
    const char *configPath,
    char *command,
    size_t commandSize,
    char *error,
    size_t errorSize
);
```

- `cc_build_command()` nhận nội dung cấu hình trực tiếp dưới dạng chuỗi.
- `cc_build_command_from_file()` đọc file cấu hình rồi tạo command.
- Hai hàm trả về `1` nếu thành công, `0` nếu có lỗi.
- `command` là buffer nhận command hoàn chỉnh.
- `error` có thể truyền `NULL` nếu không cần thông báo lỗi.

Ví dụ sử dụng:

```c
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include "compile_command.h"

int main(void)
{
    char command[65536];
    char error[256];

    if (!cc_build_command_from_file(
            "compile.txt",
            command,
            sizeof(command),
            error,
            sizeof(error))) {
        fprintf(stderr, "Config error: %s\n", error);
        return 1;
    }

    printf("Command: %s\n", command);

    int status = system(command);
    if (status == -1) {
        perror("system");
        return 1;
    }

    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        fprintf(stderr, "Compiler command failed\n");
        return 1;
    }

    return 0;
}
```

**Lưu ý:** parser tách token bằng whitespace, vì vậy tên file có dấu cách chưa được hỗ trợ. Dấu nháy trong token không phải cú pháp quote của `compile.txt`; token được xử lý như một tên/argument nguyên vẹn. Khi tạo shell command, thư viện quote từng argument bằng single quote để tránh shell diễn giải các ký tự đặc biệt trong argument.

---

## 2. Thư viện `hash_table`

### 2.1. Chức năng

`hash_table.h/.c` là hash table tổng quát, lưu cặp chuỗi:

```text
key -> value
```

Các chức năng chính:

1. Hash key bằng thuật toán **FNV-1a 64-bit**.
2. Kiểm tra một key có tồn tại hay không.
3. Insert cặp key-value. Nếu key đã tồn tại, value cũ được cập nhật.
4. Kiểm tra value hiện tại của một key có bằng value truyền vào hay không.
5. Lấy value theo key.
6. Xuất toàn bộ bucket, mã hash, key và value ra `FILE` hoặc file trên đĩa.

Collision được xử lý bằng **separate chaining**. Bảng tự tăng số bucket khi số phần tử vượt ngưỡng tải khoảng 0.75.

### 2.2. API

```c
HashTable *hash_create(size_t initialCapacity);
void hash_destroy(HashTable *table);

uint64_t hash_hash_code(const char *key);

int hash_contains(const HashTable *table, const char *key);
const char *hash_get(const HashTable *table, const char *key);

int hash_insert(HashTable *table, const char *key, const char *value);

int hash_value_equals(
    const HashTable *table,
    const char *key,
    const char *expectedValue
);

size_t hash_count(const HashTable *table);

int hash_export(const HashTable *table, FILE *output);
int hash_save(const HashTable *table, const char *filename);
int hash_load(HashTable *table, const char *filename);
```

Ý nghĩa:

| Hàm | Ý nghĩa |
|---|---|
| `hash_create(capacity)` | Tạo bảng. `capacity = 0` dùng dung lượng mặc định. |
| `hash_destroy(table)` | Giải phóng toàn bộ bảng. |
| `hash_hash_code(key)` | Trả về mã FNV-1a 64-bit của key. |
| `hash_contains(table, key)` | Trả về `1` nếu key tồn tại, ngược lại `0`. |
| `hash_get(table, key)` | Trả về value hoặc `NULL` nếu không tìm thấy. |
| `hash_insert(table, key, value)` | Thêm mới hoặc cập nhật value nếu key đã tồn tại. Trả về `1` khi thành công. |
| `hash_value_equals(table, key, value)` | Trả về `1` nếu key tồn tại và value trùng khớp chính xác. |
| `hash_count(table)` | Trả về số cặp key-value. |
| `hash_export(table, FILE*)` | Xuất toàn bộ bảng vào stream đã mở. |
| `hash_save(table, filename)` | Mở file và xuất toàn bộ bảng vào đó. |
| `hash_load(table, filename)` | Nạp các cặp key-value từ file đã lưu; key trùng sẽ được cập nhật. |

Key và value là chuỗi C kết thúc bằng `\0`; `NULL` không được chấp nhận. Chuỗi rỗng được chấp nhận.

### 2.3. Ví dụ sử dụng

```c
#include <stdio.h>
#include "gptHash.h"

int main(void)
{
    HashTable *table = hash_create(0);
    if (table == NULL) {
        fprintf(stderr, "Cannot create hash table\n");
        return 1;
    }

    if (!hash_insert(table, "src/main.c", "2026-12-26 10:30:00")) {
        fprintf(stderr, "Cannot insert key/value\n");
        hash_destroy(table);
        return 1;
    }

    if (hash_contains(table, "src/main.c")) {
        printf("Key exists\n");
    }

    if (hash_value_equals(
            table,
            "src/main.c",
            "2026-12-26 10:30:00")) {
        printf("Value matches\n");
    }

    const char *value = hash_get(table, "src/main.c");
    if (value != NULL) {
        printf("Value: %s\n", value);
    }

    /* In toàn bộ bảng ra stdout. */
    hash_export(table, stdout);

    /* Lưu toàn bộ bảng vào file. */
    if (!hash_save(table, "hash_dump.txt")) {
        fprintf(stderr, "Cannot save hash table\n");
    }

    hash_destroy(table);
    return 0;
}
```

### 2.4. Định dạng export

`hash_export()` và `hash_save()` xuất dữ liệu dạng TSV với header:

```text
bucket  hash64  key  value
```

Mỗi dòng gồm:

- `bucket`: vị trí bucket hiện tại của entry.
- `hash64`: mã hash FNV-1a 64-bit, viết dưới dạng hexadecimal 16 chữ số.
- `key`: key được lưu.
- `value`: value được lưu.

Các ký tự `\\`, tab, newline và carriage return trong key/value được escape thành `\\\\`, `\\t`, `\\n`, `\\r` để không làm hỏng cấu trúc từng dòng.

### 2.5. Nạp lại dữ liệu bằng `hash_load()`

`hash_load(table, filename)` đọc định dạng do `hash_save()` tạo ra và nạp các cặp key-value vào bảng hiện tại.

- Bảng phải được khởi tạo trước bằng `hash_create()`.
- Key chưa có sẽ được thêm mới.
- Nếu key đã tồn tại, value hiện tại sẽ được cập nhật bằng value đọc từ file.
- Bucket index và hash code được đọc để kiểm tra cấu trúc record; mã hash được tính lại từ key khi insert, nên dữ liệu vẫn được phân bố theo capacity hiện tại của bảng.
- Hàm trả về `1` nếu nạp thành công, `0` nếu không mở được file, file sai định dạng, lỗi đọc hoặc không đủ bộ nhớ.
- Nếu xảy ra lỗi sau khi đã đọc một số dòng, các dòng đã nạp trước thời điểm lỗi vẫn được giữ trong bảng.

Ví dụ nạp dữ liệu khi khởi động:

```c
HashTable *table = hash_create(0);
if (table == NULL) {
    fprintf(stderr, "Cannot create hash table\n");
    return 1;
}

if (!hash_load(table, "hash_dump.txt")) {
    /* File chưa tồn tại hoặc không đọc được; quyết định xử lý tùy ứng dụng. */
    fprintf(stderr, "Cannot load hash_dump.txt; using an empty table\n");
}

/* Tiếp tục hash_insert(), hash_get(), ... */

if (!hash_save(table, "hash_dump.txt")) {
    fprintf(stderr, "Cannot save hash_dump.txt\n");
}

hash_destroy(table);
```

Vòng đời điển hình:

```text
hash_create()
    -> hash_load()
    -> hash_contains() / hash_get() / hash_insert()
    -> hash_save()
    -> hash_destroy()
```
