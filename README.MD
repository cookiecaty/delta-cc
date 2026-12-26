26/12/2026 20:00
Đây là sản phẩm đầu tay của mình sau khi học xong https://github.com/cookiecaty/C-_labs/tree/main/g%2B%2B_linker_library_make%26cmake

Sản phẩm này là sản phẩm thử nghiệm để giúp mình học về liên kết các thư viện trong dự án thật tế, cũng để giúp mình chuyển từ competitive program thành lập trình c++ tầng sâu. 
---
Về sản phẩm này:
- Sản phẩm này được viết bằng c
- Sản phẩm này giúp mình compile lại nguyên một project c, c++, hoặc một quá trình assembly, preprocessing qua quá trình khác một cách nhanh chóng và còn giúp compile qua các giai đoạn tùy theo mình muốn
- Engine mình sử dụng chatGPT để tạo cho mình hai thư viện Hash và ModifyCommand (trong library)
- Còn core là quá trình mình viết mình học cách tích hợp thư viện, engine trong thư viện, và là tư duy cốt lõi của mình
---
Ý tưởng về sản phẩm này:
- Mình suy nghĩ có cách nào biết file nào đã compile chưa một cách tự động mà nhanh nhât. Thì mình thấy ngày giờ modify file sẽ là một dữ liệu rất nhẹ mà hoàn hảo.
---
Logic sản phẩm:
- Core tức file milymake.c sẽ lấy lệnh trong file compile và nạp hash table (có thể có hoặc không).
- Sau đó sẽ kiểm tra coi tách các phần 
[ gcc / g++ (bắt buộc)] [ compiler options (-O0, -O1, -O2, -O3, -std=*, -Wall -Wextra -Werror,...) (có thể rỗng và không khai báo tức nghĩa biên dịch sẽ hiểu -O0,...)] [ mode (none, all, alone) (mặc định none)] + [To (-E, -S, -c chỉ hoạt động khi mode là all )] + [ danh sách file ] + [nếu ở trên đặt alone thì có thể biên dịch từng file (-E, -S, -c)] để khởi tạo config cho thư viện ModifyCommand. Cùng với đó là tách các file ra mỗi file có một id quá trình biến đổi riêng hoặc giống nhau tùy theo cách mình đặt lệnh command ở trên 
- Ở đây mình sử dụng bảng băm để tối ưu việc tra cứu value tên file một cách nhanh chóng. Độ phức tạp O(1) tệ nhất O(n). Sử dụng hàm băm FNV-1. 
- Sau đó kiểm tra các file được chỉ định biên dịch trong compile xem coi có bị sửa đổi hoặc đã compile chưa (đã bị sửa đổi thì metadata ngày giờ sẽ khác metadata ngày giờ trong file hash_dump.txt)
- Nếu value khác nhau thì tức có nghĩa là do chưa chạy lấy hash nên không có hoặc là file đã bị sửa đổi dẫn đến thời gian modify của lần chạy trước khác nhau
- Nhờ vào đó có thể loại trừ các file đã compile. Không cần phải biên dịch lại từ đầu các file đã biên dịch 

---

Cách sử dụng
Cái này mình kiểm thử trên linux nên không biết windows có sài được không
B1. Cài thư viện exiftool (là thư viện coi metadata) (sudo apt install exiftool)
B2. biên dịch file milymake.c  (gcc milymake.c ./library/Hash/gptHash.c ./library/ModifyCommand/gptModify.c -o milymake)
B3. Tạo file compile và gõ theo cấu trúc tùy theo muốn biên dịch thế nào vào file compile

![Hình ảnh minh họa](images/image.png)

| Trường | Giá trị mặc định | Giải thích |
|---|---|---|
| Compiler | Không có | Bắt buộc ghi `gcc` hoặc `g++` |
| Compiler options | Rỗng | Không có `-O`, `-std` nếu không khai báo |
| Mode | `none` | Biên dịch bình thường và linking |
| Danh sách file | Không có | Bắt buộc cung cấp ít nhất một file |
| Stage trong `none` | Không có | GCC tự thực hiện compile và linking |
| Stage trong `all` | Không có | Bắt buộc chọn `-E`, `-S` hoặc `-c` |
| Stage trong `alone` | `-c` | File không chỉ định stage sẽ mặc định tạo object file |

1. NONE – Biên dịch bình thường
gcc -O2 -std=c11 none src/main.c src/math.c src/utils.c
- Biên dịch các file và linking.
- Không cần chỉ định -E, -S, -c.
- Có thể bỏ từ none vì đây là mode mặc định.

2. ALL – Tất cả file cùng một stage
gcc -O2 -std=c11 all src/main.c src/math.c src/utils.c -S

Ba lựa chọn stage:
Stage	Ý nghĩa
-E	Tiền xử lý → .i
-S	Biên dịch sang Assembly → .s
-c	Tạo object file → .o
Bạn cũng có thể viết stage ngay sau all:
gcc -O2 -std=c11 all -S src/main.c src/math.c


3. ALONE – Mỗi file một stage riêng
gcc -O2 -std=c11 alone src/main.c -E src/math.c -S src/utils.c -c


Quy tắc: -E, -S, -c đặt ngay sau file mà nó áp dụng.

Ví dụ:
main.c  -> -E
math.c  -> -S
utils.c -> -c


Nếu không ghi stage cho một file, thư viện gptModify mặc định dùng -c.
4. Ví dụ dùng G++
g++ -O2 -std=c++20 alone src/main.cpp -c src/math.cpp -S

Ở đây còn có thể biên dịch tiếp tục ở bất kì tiến trình nào. Ví dụ bạn đang ở tiến trình processing (đuôi .i) bạn có thể biên dịch qua quá trình nào bạn muốn.


B4. run file vừa mới buil (./milymake)


---
Các lỗi, điểm yếu chưa khắc phục:
- Vì sản phẩm đọc và compile file nhờ vào thời điểm thay đổi. Nên nếu bạn có lúc biên dịch theo sản phẩm mình rồi có lúc biên dịch không qua sản phẩm của mình nhưng không sửa chữa gì thì sản phẩm mình nó chỉ nhìn vào thời gian biến đổi mà nó tiến hành biên dịch lại.
- Vì sản phẩm nó nhìn thời gian nên khi ban đầu bạn muốn qua quá trình tiền xử lí rồi bạn không sửa đổi gì mà bạn muốn qua quá trình khác thì nó sẽ không biên dịch lại cho bạn vì nó chỉ nhìn thời gian để biết. Bạn phải vào cái file đó bạn save lại thì nó mới biên dịch

--> chốt lại CMake là chân lý

---
Mình có để log kiểm thử cho bạn xem nếu không thay đổi thì nó có biên dịch lại không 
log ví dụ :
`
file: a.c se bi td
file: b.c se bi td
`
là file a và file b sẽ bị biên dịch lại do bị thay đổi hoặc chưa có được mã hash
Kiểm thử bạn tự test nha làm biếng quá.
Mình để lại file a.c, b.c, b.h để test đó bạn có thể xóa đi mà không bị lỗi gì


---
Thư viện Hash của chatgpt
- Lấy ý tưởng từ unordered_map từ c++ để tìm kiếm key O(1)
Thư viện ModifyCommand của chatgpt
- để setup cấu hình và tạo command 