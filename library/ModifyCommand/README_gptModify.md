

## 1. Thư viện `gptModify`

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
