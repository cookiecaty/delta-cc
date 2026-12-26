// mình sài linux nên sẽ dùng thư viện exiftool trên linux để xem metadata ngày modify file
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "./library/Hash/gptHash.h"
#include "./library/ModifyCommand/gptModify.h"
#define MAX_LENGTH_FILE 60 // có thể biên dịch lên tới MAX_FILES file và mỗi file 60 ký tự. Nếu muốn cho file hơn 60 ký tự thì tăng lên. Nhưng đừng tăng quá!!!
#define MAX_FILES 5007 // build được 5007 file
#define METADATA_FILE "metadata"

#define FILE_HASH "hash_dump.txt" //file này dể load mã hash từ metadata cũ 
char rcp[MAX_FILES];

char fileCompile[MAX_FILES][MAX_LENGTH_FILE]; 
// đọc file compile rồi lưu nội dung file vào rcp


int flen;
int numFiles = 0;

CCConfig config;
char cmd[80000];
char err[300];
int modeCpile[MAX_FILES]; //cái này để tra loại cần chuyển đổi làm biếng sửa thư viện hash quá nên vá bằng cách này // 0 all 1 -E 2 -S 3 -c 
int curMode = 0; // 0 all 1 -E 2 -S 3 -c 
char curTypeC[20] = "CC_MODE_NONE"; // cái này là mặc định nó sẽ biên dịch tất cả file đến đích và tự động link luôn 
int curTypeI = 0; //0 none 1 alone 2 all 
int readCompile() {
    FILE *fp = fopen("compile", "rb");
    if (!fp) {
        return 0;
    }
    flen = fread(rcp, 1, sizeof(rcp)-1, fp);
    rcp[flen] = '\0';
    fclose(fp);
   
    return 1;
}
CCStage convertStage(int x) {

    switch (x) {

        case 1:
            return CC_STAGE_E;

        case 2:
            return CC_STAGE_S;

        case 3:
            return CC_STAGE_C;

        default:
            return CC_STAGE_UNSET;
    }
}

//set mode ban đầu
void applyMode() { 
    CCMode mode = CC_MODE_NONE;
    CCStage stage = CC_STAGE_UNSET;

    if (curTypeI == 1) {
        mode = CC_MODE_ALONE;
    }
    else if (curTypeI == 2) {
        mode = CC_MODE_ALL;
        stage = convertStage(curMode);
    }
    cc_config_set_mode(&config, mode, stage);
}

void thinkChoosetype(char temp[MAX_LENGTH_FILE], int getFile) {

    if (getFile && numFiles < MAX_FILES) {
        if (curTypeI == 2) {
            modeCpile[numFiles] = curMode;
        }
        strncpy(
            fileCompile[numFiles],
            temp,
            MAX_LENGTH_FILE - 1
        );
        fileCompile[numFiles][MAX_LENGTH_FILE - 1] = '\0';
        ++numFiles;
        return;
    }

    if (!strcmp(temp, "gcc")) {
        cc_config_init(&config, "gcc");
        return;
    }

    if (!strcmp(temp, "g++")) {
        cc_config_init(&config, "g++");
        return;
    }

    if (!strcmp(temp, "alone")) {
        curTypeI = 1;
        return;
    }

    if (!strcmp(temp, "all")) {
        curTypeI = 2;
        curMode = 0;
        return;
    }

    if (!strcmp(temp, "none")) {
        curTypeI = 0;
        curMode = 0;
        return;
    }

    // Nhận diện stage
    int stage = 0;

    if (!strcmp(temp, "-E")) stage = 1;
    else if (!strcmp(temp, "-S")) stage = 2;
    else if (!strcmp(temp, "-c")) stage = 3;

    if (stage != 0) {
        if (curTypeI == 2) {
            curMode = stage;
            for (int i = 0; i < numFiles; ++i) {
                modeCpile[i] = stage;
            }
        }

        else if (curTypeI == 1) {
            modeCpile[numFiles - 1] = stage;
        }

        return;
    }
    if (temp[0] == '-') {
        cc_config_add_option(&config, temp);
        return;
    }
}

// hàm thêm các file từ rcp vào fileCompile
// Hỗ trợ biên dịch tất cả đuôi
void getFileToCompile() {
    int getFile = 0;
    char temp[MAX_LENGTH_FILE];
    int havedot = 0;
    int cnt = 0;
    char preFile[MAX_LENGTH_FILE];
    for (int i = 0; i <= flen; ++i) {
        char c = rcp[i];
        if (c == ' ' || c == '\n' || c == '\0') {
            temp[cnt] = '\0';
            thinkChoosetype(temp, getFile);
            cnt = 0;
            havedot = 0;
            getFile = 0;
            continue;
        }

        if (havedot == 1) getFile = 1;
        if (c == '.') havedot = 1;
        if (cnt < MAX_LENGTH_FILE - 1) {
            temp[cnt++] = c;
        }
    }
}
void test() {
    for (int i = 0; i < numFiles; ++i) {
        printf("%s\n", fileCompile[i]);
    }
}


// tạo command và run
void p1() {
    char command[MAX_FILES];
    FILE *fp = fopen(METADATA_FILE, "w");
    if (fp == NULL) {
        perror("metadata");
        return;
    }
    fclose(fp);
    for (int i = 0; i < numFiles; ++i) {
        snprintf(command, sizeof(command),"echo '\"%s\"' >> \"%s\"", fileCompile[i], METADATA_FILE);
        system(command);

        snprintf(command, sizeof(command),"exiftool -FileModifyDate \"%s\" >> \"%s\"", fileCompile[i], METADATA_FILE);
        system(command);
    }

}


void p2() {
    HashTable *table = hash_create(0);
    hash_load(table, FILE_HASH);

    FILE *fp = fopen(METADATA_FILE, "rb");

    if (!fp) {
        printf("khong mo dc %s\n", METADATA_FILE);
        return;
    }

    char line[1024];
    char path[1024] = "";
    char time[128] = "";
    int cntId = 0;
    while (fgets(line, sizeof(line), fp)) {

        line[strcspn(line, "\r\n")] = '\0';
        if (line[0] == '"') {
            if (sscanf(line, "\"%1023[^\"]\"", path) != 1) {
                path[0] = '\0';
            }
            time[0] = '\0';
        }
        else if (strstr(line, "File Modification Date/Time")) {
            char *pos = strstr(line, " : ");
            if (pos != NULL) {
                snprintf(time, sizeof(time), "%s", pos + 3);
            }
            // Đã lấy được path và time
            if (path[0] != '\0' && time[0] != '\0') {

                // printf("t1: %s\n", path);
                // printf("t2: %s\n", time);

                // solve hashtable
                if (!hash_value_equals(table, path, time)) {
                    printf("file: %s se bi td\n", path);
                    CCStage stage = CC_STAGE_UNSET;
                    if (curTypeI == 1) {
                        stage = convertStage(modeCpile[cntId]);
                    }
                    if (cc_config_add_file(&config, path, stage)) {
                        hash_insert(table, path, time);
                    }
                }
            }
            ++cntId;
        }
    }

    fclose(fp);
    if (cc_build_command_from_config(&config,cmd, sizeof(cmd), err, sizeof(err))) {
        system(cmd);
        hash_save(table, FILE_HASH);
    }
    hash_destroy(table);
}

int main() {
    if (!readCompile()) {
        printf("khong doc duoc file compile");
        return 0;
    }
    

    getFileToCompile();
    // test();
    applyMode();
    p1();
    p2();
    
    return 0;
}