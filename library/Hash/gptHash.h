#ifndef HASH_TABLE_H
#define HASH_TABLE_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct HashTable HashTable;

/*
 * Tao bang bam.
 * initialCapacity = 0 se su dung dung luong mac dinh.
 * Tra ve NULL neu khong cap phat duoc bo nho.
 */
HashTable *hash_create(size_t initialCapacity);

/* Giai phong toan bo bang bam va cac key/value da luu. */
void hash_destroy(HashTable *table);

/* Tra ve ma bam FNV-1a 64-bit cua key. key NULL tra ve 0. */
uint64_t hash_hash_code(const char *key);

/* Tra ve 1 neu key ton tai, nguoc lai tra ve 0. */
int hash_contains(const HashTable *table, const char *key);

/*
 * Lay value theo key.
 * Tra ve con tro den value dang luu, hoac NULL neu khong tim thay.
 * Con tro nay khong duoc su dung sau khi cap nhat/xoa/huy bang bam.
 */
const char *hash_get(const HashTable *table, const char *key);

/*
 * Chen key/value. Neu key da ton tai, value cu se duoc cap nhat.
 * Tra ve 1 neu thanh cong, 0 neu tham so khong hop le/het bo nho.
 */
int hash_insert(HashTable *table, const char *key, const char *value);

/*
 * Tra ve 1 neu key ton tai va value cua no strcmp bang expectedValue.
 * Tra ve 0 neu khong ton tai hoac value khac.
 */
int hash_value_equals(const HashTable *table,
                      const char *key,
                      const char *expectedValue);

/* Tra ve so cap key/value dang duoc luu. */
size_t hash_count(const HashTable *table);

/*
 * Xuat toan bo bang bam ra FILE.
 * Moi dong co dang:
 * bucket_index<TAB>hash64<TAB>key<TAB>value
 * Ky tu tab/newline/CR/backslash trong key/value duoc escape.
 * Tra ve 1 neu ghi thanh cong, 0 neu loi.
 */
int hash_export(const HashTable *table, FILE *output);

/* Mo filename va xuat toan bo bang bam vao file. */
int hash_save(const HashTable *table, const char *filename);

/*
 * Nap cac cap key/value tu file do hash_save() tao ra.
 * Key da ton tai trong table se duoc cap nhat; key moi se duoc them.
 * Bucket index va hash code trong file duoc doc de kiem tra dinh dang;
 * hash code duoc tinh lai tu key khi chen vao bang hien tai.
 * Tra ve 1 neu nap thanh cong, 0 neu file khong hop le/loi I/O/het bo nho.
 * Neu gap loi giua chung, cac dong da nap truoc do van duoc giu trong table.
 */
int hash_load(HashTable *table, const char *filename);

#ifdef __cplusplus
}
#endif

#endif /* HASH_TABLE_H */
