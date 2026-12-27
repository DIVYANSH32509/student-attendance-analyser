# student-attendance-analyser

A console-based Student Attendance Analyzer written in C with support for classes, batches, TXT persistence, and CSV export.

## Features

- View attendance reports
- List students below 75% attendance
- Search students
- View batch analytics
- Add more students
- Update student attendance
- Manage classes and batches
- Save and load data using `attendance.txt`
- Export active batch attendance to `attendance.csv`

## Build & Run

### Windows (`build.bat`)

```bat
build.bat
attendance_analyzer.exe
```

`build.bat` uses `gcc` from `PATH` (falling back to `C:\MinGW\bin\gcc.exe`) and compiles with `-g -Wall -Wextra`.

### Manual Compilation (GCC)

```sh
gcc -g -Wall -Wextra attendance_analyzer.c -o attendance_analyzer
```
