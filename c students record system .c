#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <sys/stat.h>
#include <windows.h> /* MoveFileExA can replace an existing file on Windows. */
#endif

#define DATA_FILE "student.txt"
#define TEMP_FILE DATA_FILE ".tmp"
#define FIRST_ROLL 101
#define NAME_LEN 50
#define LINE_LEN 256

typedef struct Student {
  int rollNo;
  char name[NAME_LEN];
  int percentage100; /* 9175 means 91.75 percent. */
  struct Student *next;
} Student;

/* tail is a shortcut to the last node. Each node has only one link. */
static Student *head = NULL;
static Student *tail = NULL;
static int lastRoll = FIRST_ROLL - 1;
static bool fileHasBadRows = false;

static void freeList(Student *first)
{
    while (first != NULL) {
      Student *next = first->next;
      free(first);
      first = next;
    }
}

static void cleanup(void)
{
   freeList(head);
   head = tail = NULL;
}

/* Normal additions take constant time. Hand-edited files may be out of order. */
enum InsertResult { INSERTED, INSERT_DUPLICATE, NO_MEMORY };

static enum InsertResult insertStudent(int roll, const char *name, int marks)
{
   Student *prev = tail;
   Student *current = NULL;
   if (tail != NULL && roll <= tail->rollNo) {
      prev = NULL;
      current = head;
      while (current != NULL && current->rollNo < roll) {
         prev = current;
         current = current->next;
      }
      if (current != NULL && current->rollNo == roll)
         return INSERT_DUPLICATE;
   }

    Student *node = malloc(sizeof *node);
    if (node == NULL)
       return NO_MEMORY;

    node->rollNo = roll;
    strcpy(node->name, name); /* Both callers validate the length first. */
    node->percentage100 = marks;
    node->next = current;

    if (prev == NULL)
       head = node;
    else
       prev->next = node;
    if (current == NULL)
       tail = node;
    if (roll > lastRoll)
       lastRoll = roll;
    return INSERTED;
}

/* Unlink one node, including the first, last or only student. */
static void removeStudent(Student *target)
{
   Student *prev = NULL;
   Student *current = head;
   while (current != NULL && current != target) {
      prev = current;
      current = current->next;
   }
   if (current == NULL)
      return;
   if (prev == NULL)
      head = current->next;
   else
      prev->next = current->next;
   if (current == tail)
      tail = prev;
   free(current);
}

static Student *findByRoll(int roll)
{
   for (Student *p = head; p != NULL && p->rollNo <= roll; p = p->next)
      if (p->rollNo == roll)
         return p;
   return NULL;
}

static int compareNames(const char *a, const char *b)
{
   while (*a && tolower((unsigned char)*a) == tolower((unsigned char)*b)) {
      ++a;
      ++b;
   }
   return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

/* Read the whole line, even when it is too long or contains a NUL byte. */
enum LineStatus { LINE_OK, LINE_BAD, LINE_END, LINE_ERROR };

static enum LineStatus readLine(FILE *stream, char line[LINE_LEN])
{
    int ch;
    size_t n = 0;
    bool bad = false;
    while ((ch = fgetc(stream)) != EOF && ch != '\n') {
       if (ch == '\0' || n >= LINE_LEN - 1)
          bad = true;
       else
          line[n++] = (char)ch;
    }
    if (ferror(stream))
       return LINE_ERROR;
    if (bad)
       return LINE_BAD;
    if (ch == EOF && n == 0)
       return LINE_END;
    if (n > 0 && line[n - 1] == '\r')
       --n;
    line[n] = '\0';
    return LINE_OK;
}

static void ask(const char *prompt, char line[LINE_LEN])
{
   for (;;) {
      fputs(prompt, stdout);
      fflush(stdout);
      enum LineStatus status = readLine(stdin, line);
      if (status == LINE_OK)
         return;
      if (status == LINE_BAD) {
         puts("Input too long or invalid. Please try again.");
         continue;
      }
      if (status == LINE_ERROR) {
         fputs("\nInput error. No further changes saved.\n", stderr);
         exit(EXIT_FAILURE);
      }
      puts("\nInput ended. No further changes saved.");
      exit(EXIT_SUCCESS); /* atexit calls cleanup even in a submenu. */
   }
}

static char choice(const char *prompt, const char *allowed)
{
   char line[LINE_LEN];
    for (;;) {
       ask(prompt, line);
      if (line[0] != '\0' && line[1] == '\0') {
          int key = toupper((unsigned char)line[0]);
          if (strchr(allowed, key) != NULL)
             return (char)key;
      }
       puts(strcmp(allowed, "YN") == 0 ? "Please enter Y or N." : "Invalid Choice!");
    }
}

static bool confirm(const char *prompt)
{
   return choice(prompt, "YN") == 'Y';
}

static void pauseScreen(void)
{
   /* If a menu key is typed here, keep it for the next menu. */
   fputs("\nPress Enter to continue...", stdout);
   fflush(stdout);
   int ch = getchar();
   if (ch == '\r')
      ch = getchar();
   if (ch != EOF && ch != '\n')
      ungetc(ch, stdin);
   putchar('\n');
}

static bool validName(const char *name)
{
   if (*name == '\0' || strlen(name) >= NAME_LEN)
      return false;
   for (; *name; ++name)
      if (isspace((unsigned char)*name) || iscntrl((unsigned char)*name))
         return false;
   return true;
}

static void getName(const char *prompt, char name[NAME_LEN])
{
   char line[LINE_LEN];
   for (;;) {
      ask(prompt, line);
      if (validName(line)) {
         strcpy(name, line);
          return;
        }
        puts("Enter one nonempty name without spaces (maximum 49 characters).");
    }
}

static const char *skipSpaces(const char *s)
{
   while (isspace((unsigned char)*s))
      ++s;
   return s;
}

static bool parseRoll(const char *text, int *out)
{
   char *end;
   errno = 0;
   long value = strtol(text, &end, 10);
   if (end == text || errno == ERANGE || value < 0 || value > INT_MAX ||
      *skipSpaces(end) != '\0')
      return false;
   *out = (int)value;
   return true;
}

static int getRoll(const char *prompt)
{
   char line[LINE_LEN];
   int number;
   for (;;) {
      ask(prompt, line);
      if (parseRoll(line, &number))
         return number;
      puts("Invalid roll number. Enter a whole number.");
   }
}

/* Read decimal percentages exactly. Check the range before rounding to
 * hundredths so even 100.001 is rejected. Signs, exponents and NaN cannot
 * bypass the range check. A leading plus and values like .5 are allowed. */
static bool parsePercentage(const char *text, int *out)
{
   const char *s = skipSpaces(text);
   int whole = 0, fraction = 0, places = 0;
   bool anyDigit = false;
   if (*s == '+')
       ++s;
    while (isdigit((unsigned char)*s)) {
       anyDigit = true;
       whole = whole * 10 + (*s++ - '0');
       if (whole > 100)
          return false;
    }
    if (*s == '.') {
       ++s;
       while (isdigit((unsigned char)*s)) {
          int digit = *s++ - '0';
          anyDigit = true;
          if (whole == 100 && digit != 0)
             return false;
          ++places;
          if (places == 1)
             fraction = 10 * digit;
          else if (places == 2)
             fraction += digit;
          else if (places == 3 && digit >= 5)
             ++fraction;
       }
    }
    if (!anyDigit || *skipSpaces(s) != '\0')
       return false;
    *out = whole * 100 + fraction;
    return true;
}

static int getPercentage(const char *prompt)
{
   char line[LINE_LEN];
   int percent;
   for (;;) {
      ask(prompt, line);
      if (parsePercentage(line, &percent))
         return percent;
      puts("Invalid percentage. Enter a decimal number between 0 and 100.");
   }
}

/* ----------------------- Display and sorting ----------------------- */

#define RULE "=========================================================================="
static void displayHeader(void)
{
   puts("\n" RULE);
   printf("| %-10s | %-49s | %10s |\n", "Roll No", "Student Name", "Percentage");
   puts(RULE);
}

static void displayOne(const Student *student)
{
   int marks = student->percentage100;
   printf("| %-10d | %-49s | %6d.%02d%% |\n",
        student->rollNo, student->name, marks / 100, marks % 100);
}

static void displayAll(const Student *first)
{
   if (first == NULL) {
      puts("\nNo Records Available.");
      return;
   }
   size_t count = 0;
   displayHeader();
   for (const Student *p = first; p != NULL; p = p->next) {
      displayOne(p);
      ++count;
   }
   puts(RULE);
   printf("Total Records : %zu\n", count);
}

/* Stable merge sort on a temporary singly linked list. Picking the left
 * node on a tie keeps equal names or scores in their original order. */
static Student *mergeSort(Student *first, char key)
{
   if (first == NULL || first->next == NULL)
      return first;

  Student *slow = first;
  Student *fast = first->next;
  while (fast != NULL && fast->next != NULL) {
     slow = slow->next;
     fast = fast->next->next;
  }
  Student *second = slow->next;
  slow->next = NULL;
    Student *left = mergeSort(first, key);
    Student *right = mergeSort(second, key);
    Student dummy = {0};
    Student *end = &dummy;
    while (left && right) {
       bool leftFirst = key == 'N' ? compareNames(left->name, right->name) <= 0
                          : left->percentage100 >= right->percentage100;
       if (leftFirst) {
          end->next = left;
          left = left->next;
       } else {
          end->next = right;
          right = right->next;
       }
       end = end->next;
    }
    end->next = left ? left : right;
    return dummy.next;
}

static void displayView(char key)
{
   Student *view = NULL, *last = NULL;
   for (const Student *p = head; p != NULL; p = p->next) {
      Student *copy = malloc(sizeof *copy);
      if (copy == NULL) {
         freeList(view);
         puts("Out of memory. Original records are unchanged.");
         return;
      }
      *copy = *p;
      if (key == 'R') { /* Prepending each node builds reverse order. */
         copy->next = view;
         view = copy;
      } else {
         copy->next = NULL;
         if (last == NULL)
            view = copy;
         else
            last->next = copy;
         last = copy;
      }
   }
   if (key == 'R') {
      puts("\nStudent records in reverse order (newest first):");
    } else {
       view = mergeSort(view, key);
       puts(key == 'N' ? "\nRecords sorted by name (A-Z):"
                 : "\nRecords sorted by percentage (highest first):");
    }
    displayAll(view);
    freeList(view);
}

/* ------------------------- File handling -------------------------- */

static bool loadRecords(void)
{
   FILE *file = fopen(DATA_FILE, "r");
   if (file == NULL) {
      if (errno == ENOENT) {
          puts("No existing data file. A new database will be created after saving.");
          return true;
      }
      perror("Cannot open " DATA_FILE);
      return false;
   }

    char line[LINE_LEN];
    const char *spaces = " \t\r\n\v\f";
    size_t row = 0, loaded = 0;
    bool ok = true;
    for (;;) {
       enum LineStatus status = readLine(file, line);
       if (status == LINE_END)
          break;
       if (status == LINE_ERROR) {
          fputs("Error reading " DATA_FILE ". File left unchanged.\n", stderr);
          ok = false;
          break;
       }
       ++row;
       if (status == LINE_OK) {
          char *number = strtok(line, spaces);
          if (number == NULL)
             continue; /* Ignore blank lines. */
          char *name = strtok(NULL, spaces);
          char *percent = strtok(NULL, spaces);
          int roll, marks;
          if (name && percent && !strtok(NULL, spaces) &&
             parseRoll(number, &roll) && roll >= FIRST_ROLL &&
           validName(name) && parsePercentage(percent, &marks)) {
           enum InsertResult result = insertStudent(roll, name, marks);
           if (result == NO_MEMORY) {
              fputs("Out of memory while loading records.\n", stderr);
              ok = false;
              break;
           }
           if (result == INSERTED) {
              ++loaded;
              continue;
           }
         }
      }
      fprintf(stderr, "Skipped invalid or duplicate record on line %zu.\n", row);
      fileHasBadRows = true;
    }
    if (fclose(file) != 0) {
       perror("Cannot close " DATA_FILE);
       ok = false;
    }
    if (ok) {
       printf("%zu record(s) loaded from " DATA_FILE ".\n", loaded);
       if (fileHasBadRows)
          puts("Read-only mode. Fix the reported lines in " DATA_FILE " and restart.");
    }
    return ok;
}

/* On Windows even older C runtimes support _O_EXCL, but some ignore the
 * C11 "x" in fopen. Never overwrite an existing temporary file. */
static FILE *createTempFile(void)
{
#ifdef _WIN32
   int fd = _open(TEMP_FILE, _O_WRONLY | _O_CREAT | _O_EXCL | _O_TEXT,
             _S_IREAD | _S_IWRITE);
   if (fd == -1)
      return NULL;
   FILE *stream = _fdopen(fd, "w");
   if (stream == NULL) {
      int savedError = errno;
      _close(fd);
      remove(TEMP_FILE);
      errno = savedError;
   }
   return stream;
#else
  return fopen(TEMP_FILE, "wx");
#endif
}

static bool saveRecords(void)
{
   if (fileHasBadRows) {
      puts("Save blocked to protect " DATA_FILE ". Fix the reported lines and restart.");
      return false;
   }
   /* Exclusive creation avoids truncating a previous temporary file. */
   FILE *file = createTempFile();
   if (file == NULL) {
      perror("Cannot create " TEMP_FILE);
      return false;
   }

   bool ok = true;
   for (const Student *p = head; p != NULL; p = p->next) {
      int m = p->percentage100;
      if (fprintf(file, "%d %s %d.%02d\n", p->rollNo, p->name, m / 100, m % 100) < 0) {
         ok = false;
         break;
      }
   }
   if (fclose(file) != 0)
      ok = false;
   if (ok) {
#ifdef _WIN32
      ok = MoveFileExA(TEMP_FILE, DATA_FILE,
                   MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)
!= 0;
#else
      ok = rename(TEMP_FILE, DATA_FILE) == 0;
#endif
   }
   if (!ok) {
      if (remove(TEMP_FILE) != 0)
         perror("Cannot remove " TEMP_FILE);
      puts("Save failed. The previous data file was not replaced.");
      return false;
   }
   puts("Records saved successfully.");
   return true;
}
/* -------------------------- Menu actions -------------------------- */

static void addStudent(void)
{
   do {
      if (lastRoll == INT_MAX) {
         puts("No more roll numbers available.");
         return;
      }
      int roll = lastRoll + 1;
      printf("\nGenerated Roll Number: %d\n", roll);
      char name[NAME_LEN];
      getName("Enter Student Name: ", name);
      int marks = getPercentage("Enter Percentage (0-100): ");
      if (insertStudent(roll, name, marks) != INSERTED) {
         puts("Could not add student. Out of memory.");
         return;
      }
      puts("Student record added successfully.");
   } while (confirm("Do you want to add more (Y/N)? "));
}

/* Two students can have the same name. Make the user choose a matching
 * roll number before changing either record. */
static Student *findByName(const char *name)
{
   Student *match = NULL;
   size_t matches = 0;
   for (Student *p = head; p != NULL; p = p->next) {
      if (compareNames(p->name, name) == 0) {
         match = p;
         ++matches;
      }
   }
   if (matches == 0)
      puts("Record Not Found.");
   if (matches <= 1)
      return match;

  puts("Multiple students have this name. Choose by roll number.");
  displayHeader();
  for (Student *p = head; p != NULL; p = p->next)
     if (compareNames(p->name, name) == 0)
        displayOne(p);
  puts(RULE);
  for (;;) {
        int roll = getRoll("Enter a matching roll number (0 to cancel): ");
        if (roll == 0) {
           puts("Selection cancelled.");
           return NULL;
        }
        match = findByRoll(roll);
        if (match != NULL && compareNames(match->name, name) == 0)
           return match;
        puts("That roll number does not match the name.");
    }
}

static void modifyStudent(Student *student)
{
   puts("\nMODIFY STUDENT RECORD OPTIONS\n"
       "[N] Modify Student Name\n"
       "[P] Modify Percentage\n"
       "[B] Back");
   char key = choice("Enter choice: ", "NPB");
   if (key == 'B') {
      puts("No changes made.");
      return;
   }

    /* Keep the proposed values separate until the user confirms. */
    char name[NAME_LEN];
    int marks = student->percentage100;
    if (key == 'N')
       getName("Enter New Student Name: ", name);
    else
       marks = getPercentage("Enter New Percentage (0-100): ");

    if (confirm("Save Changes? (Y/N): ")) {
       if (key == 'N')
          strcpy(student->name, name);
       else
          student->percentage100 = marks;
       puts("Record modified successfully.");
    } else {
       puts("Modification cancelled.");
    }
}

static void searchMenu(bool deleting)
{
   for (;;) {
   puts(deleting ? "\nDELETE STUDENT RECORD" : "\nMODIFY STUDENT RECORD");
   puts("[R] Search by Roll Number\n"
       "[N] Search by Student Name\n"
       "[B] Back to Main Menu");
   char key = choice("Enter choice: ", "RNB");
   if (key == 'B')
      return;
   Student *student;
   if (key == 'R') {
      student = findByRoll(getRoll("Enter Roll Number: "));
      if (student == NULL)
         puts("Record Not Found.");
   } else {
      char name[NAME_LEN];
      getName("Enter Student Name: ", name);
      student = findByName(name);
   }
   if (student == NULL)
      continue;

        puts(deleting ? "\nRecord found:" : "\nCurrent record:");
        displayHeader();
        displayOne(student);
        puts(RULE);
        if (!deleting) {
           modifyStudent(student);
        } else if (confirm("Delete this record? (Y/N): ")) {
           removeStudent(student);
           puts("Record deleted successfully.");
        } else {
           puts("Deletion cancelled.");
        }
    }
}

static void sortMenu(void)
{
   for (;;) {
      puts("\nSORT STUDENT RECORDS\n"
          "[N] Sort by Student Name\n"
          "[P] Sort by Percentage\n"
          "[B] Back to Main Menu");
      char key = choice("Enter choice: ", "NPB");
      if (key == 'B')
         return;
        displayView(key);
        pauseScreen();
    }
}

static bool exitMenu(void)
{
   puts("\nEXIT CONFIRMATION\n"
       "[S] Save Changes and Exit\n"
       "[E] Exit Without Saving\n"
       "[C] Cancel");
   switch (choice("Enter choice: ", "SEC")) {
      case 'S':
         if (!saveRecords())
            return false;
         puts("Thank you for using Student Record Management System.");
         return true;
      case 'E':
         puts("Exiting without saving. Unsaved changes will be lost.");
         return true;
      default:
         puts("Exit cancelled.");
         return false;
   }
}

int main(void)
{
   if (atexit(cleanup) != 0) {
      fputs("Cannot register memory cleanup.\n", stderr);
      return EXIT_FAILURE;
   }
   if (!loadRecords())
      return EXIT_FAILURE;

    for (;;) {
      puts("\n*************************************************\n"
           "     STUDENT RECORD MANAGEMENT SYSTEM\n"
           "*************************************************\n"
           "[A] Add New Student Record\n"
           "[D] Delete Student Record\n"
           "[M] Modify Student Record\n"
           "[S] Show All Student Records\n"
           "[T] Sort Student Records\n"
           "[R] Reverse Student Records\n"
           "[V] Save Records\n"
            "[E] Exit Program\n"
            "*************************************************");
        char key = choice("Enter your choice: ", "ADMSTRVE");
        if (fileHasBadRows && strchr("ADM", key)) {
           puts("Read-only mode. Fix " DATA_FILE " and restart before editing.");
           continue;
        }
        switch (key) {
           case 'A': addStudent();    break;
           case 'D': searchMenu(true); break;
           case 'M': searchMenu(false); break;
           case 'S': displayAll(head); break;
           case 'T': sortMenu();     continue;
           case 'R': displayView('R'); break;
           case 'V': saveRecords(); break;
           case 'E':
               if (exitMenu())
                  return EXIT_SUCCESS;
               continue;
        }
        pauseScreen();
    }
}
