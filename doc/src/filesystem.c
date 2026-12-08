#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NUM_OF_SECTORS 100 
#define SECTOR_SIZE 512
#define ENTRIES_PER_DIR 25
#define DATA_SIZE 504
#define ROOT_DIR_SECTOR 0
#define MAX_NAME_LENGTH 8


int curDir = 0;

struct {
    int isOpen;
    int dirSec, dirIdx;   // where the file's row is
    char mode;            // I, O, or U
    int pos;              // cursor
} openInfo;

//below is the given code for disk sectors 
/*The first structure represents a directory sector. 
The second represents a sector containing the contents 
of a regular file. The sector array must be declared 
after the union definition.*/
union block { 
    struct { 
        int back; // link to the previous sector
        int frwd; // the link to the next sector
        int free; // unused 
        struct { 
            char type; 
            char name[9]; 
            int link; 
            short size; 
        } 
        dir[25]; 
    } 
    directory; 
    struct { 
        int backf; 
        int frwdf; 
        char userdata[DATA_SIZE]; 
    } 
    data; 
};

/* acts as main disk */
union block disk[NUM_OF_SECTORS];


struct nodeType {
    int info; //free box
    struct nodeType *link; //next item 
};

//pointer for top of sector
struct nodeType *freeList = NULL; 

//make a list of 99 EMPTY blocks.
void buildList(void){
    for (int s=99; s>=1; s--){
        struct nodeType *n = malloc(sizeof *n); 
        n->info = s;
        n->link = freeList;
        freeList = n;
    }
}



//remove a blocks from EMPTY when it's being used
int Remove(void){
    if(freeList ==NULL) return -1;
    struct nodeType *n = freeList;
    int s = n->info; 
    freeList = n->link; 
    free(n);
    return s; 
}


//insert puts empty blocks back after delete 
void Insert(int s){
    struct nodeType *n = malloc(sizeof *n);
    n->info = s;
    n->link = freeList; 
    freeList = n; 
}

//blanket folder in box s 
void initDir(int s)          
{
    memset(&disk[s], 0, sizeof disk[s]);
    disk[s].directory.back = -1;
    disk[s].directory.frwd = 0;
    disk[s].directory.free = 25;  //25 free slots
    for (int i = 0; i < 25; i++) {
        disk[s].directory.dir[i].type = 'F';
        disk[s].directory.dir[i].link = 0;
    }
}



static void initializeDisk(void)
{
    initDir(0);                       
    disk[0].directory.back = -1;
    disk[0].directory.frwd = -1;
    buildList();                     
}

static int findFreeDirectoryEntry(void)
{
    for (int i = 0; i < ENTRIES_PER_DIR; i++) {
        if (disk[curDir].directory.dir[i].type == 'F') {
            return i;
        }
    }
    return -1;
}

static int findDirectoryEntry(const char name[])
{
    for (int i = 0; i < ENTRIES_PER_DIR; i++) {
        if (disk[curDir].directory.dir[i].type != 'F' &&
            strcmp(disk[curDir].directory.dir[i].name, name) == 0) {
            return i;
        }
    }
    return -1;
}




/* --------------------------------------- FILE FUNCTIONS ---------------------------------------*/
void destroyList(void){
    while (freeList != NULL) {
        struct nodeType *n = freeList;
        freeList = freeList->link;
        free(n);
    }
}


void createFile(char type, const char name[])
{
    if (name == NULL || name[0] == '\0') {
        fprintf(stderr, "Error: file name cannot be empty.\n");
        return;
    }
    if (strlen(name) > MAX_NAME_LENGTH) {
        fprintf(stderr, "Error: file name must be at most %d characters.\n",
                MAX_NAME_LENGTH);
        return;
    }
    if (findDirectoryEntry(name) != -1) {
        fprintf(stderr, "Error: file or directory '%s' already exists.\n", name);
        return;
    }

    int dir_index = findFreeDirectoryEntry();
    if (dir_index == -1) {
        fprintf(stderr, "Error: root directory is full.\n");
        return;
    }

    int data_sector = Remove();
    if (data_sector == -1) {
        fprintf(stderr, "Error: disk is full.\n");
        return;
    }

    if (type == 'D') {
        initDir(data_sector);
    } else {
        disk[data_sector].data.backf = 0;
        disk[data_sector].data.frwdf = 0;
        memset(disk[data_sector].data.userdata, 0, DATA_SIZE);
    }



    disk[curDir].directory.dir[dir_index].type = type;
    strcpy(disk[curDir].directory.dir[dir_index].name, name);
    disk[curDir].directory.dir[dir_index].link = data_sector;
    disk[curDir].directory.dir[dir_index].size = 0;
    disk[curDir].directory.free--;

    printf("Created file '%s' in data sector %d.\n", name, data_sector);
}



void deleteFile(const char name[])
{
    int dir_index = findDirectoryEntry(name);
    if (dir_index == -1) {
        fprintf(stderr, "Error: file '%s' was not found.\n", name);
        return;
    }
    int link = disk[curDir].directory.dir[dir_index].link;
    
    if (disk[curDir].directory.dir[dir_index].type == 'D' && disk[link].directory.free != 25) {
        printf("Error: directory '%s' is not empty.\n", name);
        return;
    }

    if (openInfo.isOpen && openInfo.dirSec == curDir && openInfo.dirIdx == dir_index) {
        printf("Error: '%s' is open. CLOSE it first.\n", name);
        return;
    }

    int sector = disk[curDir].directory.dir[dir_index].link;
    while (sector != 0) {
        if (sector <= 0 || sector >= NUM_OF_SECTORS) {
            fprintf(stderr, "Error: invalid data-sector link for '%s'.\n", name);
            break;
        }

        int next_sector = disk[sector].data.frwdf;
        Insert(sector);
        memset(&disk[sector], 0, sizeof(disk[sector]));
        sector = next_sector;
    }

    memset(&disk[curDir].directory.dir[dir_index], 0,
           sizeof(disk[curDir].directory.dir[dir_index]));
    disk[curDir].directory.dir[dir_index].type = 'F';
    disk[curDir].directory.dir[dir_index].link = 0;
    disk[curDir].directory.free++;

    printf("Deleted file '%s'.\n", name);
}



void listFiles(void)
{
    int found = 0;

    printf("Type  Name      Size  First sector\n");
    printf("----  --------  ----  ------------\n");

    for (int i = 0; i < ENTRIES_PER_DIR; i++) {
        if (disk[curDir].directory.dir[i].type != 'F') {
            printf("%-4c  %-8s  %-4d  %d\n", disk[curDir].directory.dir[i].type, disk[curDir].directory.dir[i].name,
                disk[curDir].directory.dir[i].size, disk[curDir].directory.dir[i].link);
            found = 1;
        }
    }

    if (!found) {
        printf("(directory is empty)\n");
    
    }
}


void Root(){
    curDir = ROOT_DIR_SECTOR;
    printf("moved to root\n");
}

void openFile(const char name[], char mode) {
    
    if (openInfo.isOpen) {
        printf("A file is already open. CLOSE it first to open another\n"); 
        return;
    }
    int index = findDirectoryEntry(name);
    
    if (index == -1) {
        printf("Error: file not found.\n");
        return;
    }

    if (disk[curDir].directory.dir[index].type != 'U') {
        printf("Error: '%s' is a directory.\n", name);
        return;
    }

    if (mode != 'I' && mode != 'O' && mode != 'U') {
        printf("mode must be I, O, or U.\n");
        return;
    }
    openInfo.isOpen = 1;
    openInfo.dirSec = curDir;
    openInfo.dirIdx = index;
    openInfo.mode = mode;
    openInfo.pos = (mode == 'O') ? disk[curDir].directory.dir[index].size : 0;


    printf("Opened file '%s'.\n", name);
}

void closeFile(void){
    if (!openInfo.isOpen) {
        printf("No file is curently open.\n");
        return;
    }

    openInfo.isOpen = 0;
    openInfo.dirSec = 0;
    openInfo.dirIdx = 0;
    openInfo.mode = '\0';
    openInfo.pos = 0;

    printf("File closed!\n");

}

void readFile(int amount){
    if (!openInfo.isOpen) {
        printf("No file is open...\n");
        return;
    }

    if (openInfo.mode == 'O'){
        printf("file is write only!\n");
        return; 
    }

    int dirIndex = openInfo.dirIdx;
    int fileSize = disk[openInfo.dirSec].directory.dir[dirIndex].size;
    if (openInfo.pos >= fileSize) {
        printf("End of the file.\n");
        return;
    }

    if (amount > fileSize - openInfo.pos) { //move w position
        amount = fileSize - openInfo.pos;
    }

    int bytesRead = 0;
    while (bytesRead < amount) {

        int sector = disk[openInfo.dirSec].directory.dir[dirIndex].link;

        int sectorNum = openInfo.pos / DATA_SIZE;

        // follow the linked list to the right sector.
        for (int i = 0; i < sectorNum; i++) {
            sector = disk[sector].data.frwdf;
        }

        int offset = openInfo.pos % DATA_SIZE;
        int available = DATA_SIZE - offset;
        int amount2Read = amount - bytesRead;

        if (amount2Read > available) {
            amount2Read = available;
        }

        fwrite(&disk[sector].data.userdata[offset], sizeof(char), amount2Read, stdout);
        openInfo.pos += amount2Read;
        bytesRead += amount2Read;

    }
    printf("\n");
}

void writeFile(const char text[]){
    if (!openInfo.isOpen) {
        printf("No file is open...\n");
        return;
    }

    if (openInfo.mode == 'I') {
        printf("file is read-only!\n");
        return;
    }

    int dirIndex = openInfo.dirIdx;
    int length = strlen(text);
    int bytesWritten = 0;

    while (bytesWritten < length) {

        int sector = disk[openInfo.dirSec].directory.dir[dirIndex].link;

        int sectorNum = openInfo.pos / DATA_SIZE;

        // follow linked list
        for (int i = 0; i < sectorNum; i++) {

            int next = disk[sector].data.frwdf;
            // use another sector if needed
            if (next == 0) {
                next = Remove();

                if (next == -1) {
                    printf("disk is full\n");
                    return;
                }

                disk[sector].data.frwdf = next;
                disk[next].data.backf = sector;
                disk[next].data.frwdf = 0;

                memset(disk[next].data.userdata, 0, DATA_SIZE);
            }

            sector = next;
        }

        int offset = openInfo.pos % DATA_SIZE;
        int available = DATA_SIZE - offset;
        int amountToWrite = length - bytesWritten;

        if (amountToWrite > available) {
            amountToWrite = available;
        }
        memcpy(&disk[sector].data.userdata[offset], &text[bytesWritten], amountToWrite);

        openInfo.pos += amountToWrite;
        bytesWritten += amountToWrite;
    }

    // change file size to match
    if (openInfo.pos >disk[openInfo.dirSec].directory.dir[dirIndex].size) {
        disk[openInfo.dirSec].directory.dir[dirIndex].size = openInfo.pos;
    }

    printf("wrote %d bytes in file.\n", bytesWritten);
}

void seekFile(int pos){
    
    if (!openInfo.isOpen) { 
        printf("No file is open...\n"); 
        return; 
    }

    if (pos < 0) { 
        printf("Position can't be negative.\n"); 
        return; 
    }

    short fileSize = disk[openInfo.dirSec].directory.dir[openInfo.dirIdx].size;

    if (pos > fileSize) {
        printf("Position is past the end of the file.\n");
        return;
    }

    openInfo.pos = pos;
    printf("File cursor moved to position %d.\n", pos);
}

void changeDir(const char name[]){
    

    //looking for directory in the current director
    for (int i = 0; i < ENTRIES_PER_DIR; i++) {
        if (disk[curDir].directory.dir[i].type == 'D' &&
            strcmp(disk[curDir].directory.dir[i].name, name) == 0) {

            curDir = disk[curDir].directory.dir[i].link;
            printf("Changed directory to '%s'.\n", name);
            return;
        }
    }

    printf("Directory '%s' was not found.\n", name);
}



//TODO: Main command loop (should be at the bottom)
int main(int argc, char *argv[]) {
    if (sizeof(disk[0].directory.dir[0]) != 20 || sizeof(union block) != 512) {
        printf("Error: structure sizes are wrong\n");
        return 1;
    }

    initializeDisk();

    printf("Enter an input to use our file system! It is case sensitive.\nFor info on commands, type INFO and enter. To exit, type EXIT and enter.\n");
    
    char userInput[520]; // to store input that is not the commands. since data max is 504... 520 should be enough to be safe
    char userCommand[20];

    while(1){
        printf("CS149FS> ");

        if (fgets(userInput, sizeof(userInput), stdin) == NULL) {
            destroyList();
            break;
        }
        userInput[strcspn(userInput, "\n")] = '\0';
        sscanf(userInput, "%19s", userCommand);

        if (strcmp(userCommand, "INFO") == 0){
            printf("Commands are:\n");
            printf("  CREATE U <filename> - creates an empty regular file and adds its entry to the current directory.\n");
            printf("  CREATE D <dirname> - allocates and initializes a directory sector and adds an entry of type D to the current directory.\n");
            printf("  DELETE <filename> - deletes file in directory");
            printf("  OPEN <mode> <filename> - mode can be I (read only), O (write only) or U(both)");
            printf("  DIR - displays the names and types of all occupied entries in the current directory and the sizes of regular files. If the directory occupies more than one sector, display entries from all linked directory sectors.");
            printf("  WRITE <count> <data> - writes an inputted amount of bytes into the current opened file at where the position of the cursor is.");
            printf("  READ <count> - reads an inputted amount of bytes from the current position of the cursor of the opened file.");
            printf("  SEEK <position> - moves the cursor to an inputted position in the file. All files start at 0.");
            printf("  CLOSE - closes current opened file.");
            printf("  CD <directory> - moves into a directory inside the current directory.");
            printf("  ROOT - returns to the root directory.");
            printf("  EXIT - exits the program.");

        } else if (strcmp(userCommand, "EXIT") == 0){
            destroyList();
            break;
        } else if (strcmp(userCommand, "CREATE") == 0){
            printf("Creating file or directory...\n");
            char mode;
            char fileName[9];
            if (sscanf(userInput, "%19s %c %8s", userCommand, &mode, fileName) == 3) {
                createFile(mode, fileName);
            } else {
                printf("to use: CREATE <U or D> <filename>\n");
            }
        } else if (strcmp(userCommand, "DELETE") == 0){
            
            char fileName[9];
            if (sscanf(userInput, "%19s %8s",userCommand, fileName) == 2) {
                printf("Deleting file...\n");
                deleteFile(fileName);
            } else {
                printf("to use: DELETE <filename>\n");
            }
        } else if (strcmp(userCommand, "ROOT") == 0){
            printf("Moving to root.\n");
            Root();
        } else if (strcmp(userCommand, "OPEN") == 0){
            char mode;
            char fileName[9];
            if (sscanf(userInput, "%19s %c %8s", userCommand, &mode, fileName) == 3) {
                openFile(fileName, mode);
            } else {
                printf("to use: OPEN <mode> <filename>\n");
            }
        } else if (strcmp(userCommand, "CLOSE") == 0){
            printf("Closing file...\n");
            closeFile();
        } else if (strcmp(userCommand, "READ") == 0){
            
            int amount;
            if (sscanf(userInput, "%19s %d", userCommand, &amount) == 2) {
                printf("Reading file...\n");
                readFile(amount);
            } else {
                printf("to use: READ <number of bytes>\n");
            }
        } else if (strcmp(userCommand, "WRITE") == 0){
            printf("Writing to file...\n");
            int n;
            char *p = userInput + 5;            // skip "WRITE"
            char *end;
            while (*p == ' ') p++;
            n = (int)strtol(p, &end, 10);
            if (end == p || *end != ' ' || n <= 0) {
                printf("to use: WRITE <count> <data>\n");
            } else if ((int)strlen(end + 1) < n) {
                printf("Error: fewer than %d bytes given.\n", n);
            } else {
                char text[505];
                if (n > 504) n = 504;
                memcpy(text, end + 1, n);
                text[n] = '\0';
                writeFile(text);
            }

        } else if (strcmp(userCommand, "SEEK") == 0){
            int position;
            if (sscanf(userInput, "%*s %d", &position) == 1) {
                printf("moving position in file...\n");
                seekFile(position);
            } else{
                printf("to use: SEEK <position>");
            }
        } else if (strcmp(userCommand, "DIR") == 0){
            printf("listing files...\n");
            listFiles();
        } else if (strcmp(userCommand, "CD") == 0){
            printf("Moving directories.\n");
            char directoryName[20];
            if (sscanf(userInput, "%19s %19s", userCommand, directoryName) == 2) {
                changeDir(directoryName);
            } else {
                printf("to use: CD <directory-name>\n");
            }
        } 
         else {
            printf("Please enter a valid command. (Case sensitive)\n");
        }
        
    }
}