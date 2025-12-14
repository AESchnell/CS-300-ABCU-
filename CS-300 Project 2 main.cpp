// ProjectTwo.cpp
// Written by Austin Schneller for SNHU CS-300 Project 2
// Prompts for a file name, reads the course data file, stores Course objects in the chosen structure
// Includes menu with options 1 (load), 2 (print sorted list), 3 (print one course), 9 (exit)
// Sorts alphanumerically from lowest to highest and prints all courses
// For a given course, prints title and prerequisites including prerequisite numbers and titles
// Includes input validation and clear errors
// Data structure uses a hash table

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

using namespace std;

// -----------------------------
// Course object
// -----------------------------
struct Course {
    string number;                  // e.g., "CSCI200"
    string title;                   // e.g., "Data Structures"
    vector<string> prereqNumbers;   // e.g., {"CSCI100", "MATH201"}
};

// -----------------------------
// Utility helpers
// -----------------------------

// Trim whitespace from both ends of a string.
static string trim(const string& s) {
    size_t start = 0;
    while (start < s.size() && isspace(static_cast<unsigned char>(s[start]))) {
        start++;
    }

    size_t end = s.size();
    while (end > start && isspace(static_cast<unsigned char>(s[end - 1]))) {
        end--;
    }

    return s.substr(start, end - start);
}

// Convert to uppercase for consistent keys and lookups.
static string toUpper(string s) {
    for (char& ch : s) {
        ch = static_cast<char>(toupper(static_cast<unsigned char>(ch)));
    }
    return s;
}

// Remove internal spaces so input like "CSCI 400" becomes "CSCI400".
static string removeSpaces(string s) {
    s.erase(remove_if(s.begin(), s.end(),
                      [](unsigned char c) { return isspace(c); }),
            s.end());
    return s;
}

// Normalize a course ID consistently:
// trim -> remove internal spaces -> uppercase
static string normalizeCourseId(const string& raw) {
    return toUpper(removeSpaces(trim(raw)));
}

// Split a simple CSV line by commas.
// Input format: courseNumber, courseTitle, prereq1, prereq2, ...
static vector<string> splitCSV(const string& line) {
    vector<string> tokens;
    string token;
    stringstream ss(line);

    while (getline(ss, token, ',')) {
        tokens.push_back(trim(token));
    }

    return tokens;
}

// De-duplicate a vector while preserving the original order.
// Used to clean up prerequisite lists so duplicates do not print twice.
static void dedupePreserveOrder(vector<string>& items) {
    unordered_set<string> seen;
    vector<string> out;
    out.reserve(items.size());

    for (const string& x : items) {
        if (seen.insert(x).second) {
            out.push_back(x);
        }
    }

    items.swap(out);
}

// -----------------------------
// Validation helpers
// -----------------------------

// Warn if any prerequisites reference courses not found in the loaded file.
static void warnOnUnknownPrereqs(const unordered_map<string, Course>& table) {
    for (const auto& pair : table) {
        const Course& c = pair.second;

        for (const string& prereq : c.prereqNumbers) {
            if (table.find(prereq) == table.end()) {
                cout << "Warning: Course '" << c.number
                     << "' lists prerequisite '" << prereq
                     << "' which was not found in the loaded data." << endl;
            }
        }
    }
}

// DFS helper for cycle detection.
// state: 0=unvisited, 1=visiting (on recursion stack), 2=done
static bool dfsCycle(
    const string& node,
    const unordered_map<string, Course>& table,
    unordered_map<string, int>& state,
    unordered_map<string, string>& parent,
    vector<string>& cyclePath
) {
    state[node] = 1; // visiting

    auto it = table.find(node);
    if (it != table.end()) {
        for (const string& nxt : it->second.prereqNumbers) {

            // Only consider edges to courses that exist in the table.
            // Unknown prereqs are warned elsewhere.
            if (table.find(nxt) == table.end()) {
                continue;
            }

            if (state[nxt] == 0) {
                parent[nxt] = node;
                if (dfsCycle(nxt, table, state, parent, cyclePath)) {
                    return true;
                }
            } else if (state[nxt] == 1) {
                // Found a back edge => cycle exists.
                cyclePath.clear();
                cyclePath.push_back(nxt);

                string cur = node;
                while (cur != nxt && !cur.empty()) {
                    cyclePath.push_back(cur);
                    auto pit = parent.find(cur);
                    cur = (pit != parent.end()) ? pit->second : "";
                }
                cyclePath.push_back(nxt);

                reverse(cyclePath.begin(), cyclePath.end());
                return true;
            }
        }
    }

    state[node] = 2; // done
    return false;
}

// Detect and warn on cyclic prerequisite relationships (A -> B -> A).
static void warnOnCycles(const unordered_map<string, Course>& table) {
    unordered_map<string, int> state;         // node visitation state
    unordered_map<string, string> parent;     // parent pointers for cycle reconstruction

    // Initialize all nodes to unvisited.
    for (const auto& pair : table) {
        state[pair.first] = 0;
    }

    vector<string> cyclePath;

    for (const auto& pair : table) {
        const string& start = pair.first;

        if (state[start] == 0) {
            parent[start] = "";
            if (dfsCycle(start, table, state, parent, cyclePath)) {
                cout << "Warning: Cyclic prerequisite relationship detected: ";
                for (size_t i = 0; i < cyclePath.size(); i++) {
                    cout << cyclePath[i];
                    if (i + 1 < cyclePath.size()) {
                        cout << " -> ";
                    }
                }
                cout << endl;

                // Stops after finding one cycle to keep output readable.
                return;
            }
        }
    }
}

// -----------------------------
// Read file into data structure
// -----------------------------

// DESIGN NOTE:
// Hash tables do not maintain order.
// To print sorted output this collects all keys, sort them, then print in that order.
static bool loadCourses(const string& fileNameRaw, unordered_map<string, Course>& table) {
    table.clear();

    string fileName = trim(fileNameRaw);
    if (fileName.empty()) {
        cout << "Error: File name cannot be empty." << endl;
        return false;
    }

    ifstream file(fileName);
    if (!file.is_open()) {
        cout << "Error: Could not open file '" << fileName << "'." << endl;
        return false;
    }

    string line;
    int lineNumber = 0;

    while (getline(file, line)) {
        lineNumber++;
        line = trim(line);

        if (line.empty()) {
            continue;
        }

        vector<string> fields = splitCSV(line);

        // Need at least course number + title
        if (fields.size() < 2) {
            cout << "Warning: Skipping malformed line " << lineNumber
                 << " (missing course number/title)." << endl;
            continue;
        }

        Course c;
        c.number = normalizeCourseId(fields[0]);
        c.title  = trim(fields[1]);

        if (c.number.empty() || c.title.empty()) {
            cout << "Warning: Skipping malformed line " << lineNumber
                 << " (empty course number/title)." << endl;
            continue;
        }

        // Parse prerequisites
        for (size_t i = 2; i < fields.size(); i++) {
            string prereq = normalizeCourseId(fields[i]);
            if (prereq.empty()) {
                continue;
            }

            // Prevent self prerequisite explicitly
            if (prereq == c.number) {
                cout << "Warning: " << c.number
                     << " lists itself as a prerequisite. Ignoring that prerequisite." << endl;
                continue;
            }

            c.prereqNumbers.push_back(prereq);
        }

        // Deduplicates prerequisites, prevents duplicates from printing later.
        dedupePreserveOrder(c.prereqNumbers);

        // Explicit duplicate handling: warn + overwrite
        if (table.find(c.number) != table.end()) {
            cout << "Warning: Duplicate course number '" << c.number
                 << "' found on line " << lineNumber
                 << ". Overwriting previous entry." << endl;
        }

        table[c.number] = c;
    }

    file.close();

    if (table.empty()) {
        cout << "Error: No valid course records were loaded from '" << fileName << "'." << endl;
        return false;
    }

    // Validations (warnings only)
    warnOnUnknownPrereqs(table);
    warnOnCycles(table);

    return true;
}

// -----------------------------
// Sort and print course list
// -----------------------------

static vector<string> getSortedCourseNumbers(const unordered_map<string, Course>& table) {
    vector<string> keys;
    keys.reserve(table.size());

    for (const auto& pair : table) {
        keys.push_back(pair.first);
    }

    sort(keys.begin(), keys.end()); // comparison sort
    return keys;
}

static void printCourseList(const unordered_map<string, Course>& table) {
    if (table.empty()) {
        cout << "Error: No course data is available to print." << endl;
        return;
    }

    vector<string> sorted = getSortedCourseNumbers(table);

    for (const string& key : sorted) {
        const Course& c = table.at(key);
        cout << c.number << ", " << c.title << endl;
    }
}

// -----------------------------
// Print course information (numbers + titles for prerequisites)
// -----------------------------

static void printCourseInfo(const unordered_map<string, Course>& table, const string& rawInput) {
    if (table.empty()) {
        cout << "Error: No course data is loaded." << endl;
        return;
    }

    string input = trim(rawInput);
    if (input.empty()) {
        cout << "Error: Course number cannot be empty." << endl;
        return;
    }

    string courseNumber = normalizeCourseId(input);

    auto it = table.find(courseNumber);
    if (it == table.end()) {
        cout << "Course not found: " << courseNumber << endl;
        return;
    }

    const Course& c = it->second;

    cout << c.number << ", " << c.title << endl;

    if (c.prereqNumbers.empty()) {
        cout << "Prerequisites: None" << endl;
        return;
    }

    // Show prerequisite numbers and titles
    cout << "Prerequisites: ";

    for (size_t i = 0; i < c.prereqNumbers.size(); i++) {
        const string& prereqNum = c.prereqNumbers[i];

        if (i > 0) {
            cout << ", ";
        }

        auto pit = table.find(prereqNum);
        if (pit != table.end()) {
            cout << prereqNum << " (" << pit->second.title << ")";
        } else {
            cout << prereqNum << " (Title not found)";
        }
    }

    cout << endl;
}

// -----------------------------
// Menu
// -----------------------------

static void printMenu() {
    cout << endl;
    cout << "Menu:" << endl;
    cout << "  1. Load the file data into the data structure" << endl;
    cout << "  2. Print an alphanumerically ordered list of all the courses" << endl;
    cout << "  3. Print the course title and the prerequisites for a course" << endl;
    cout << "  9. Exit the program" << endl;
    cout << endl;
}

static int readMenuChoice() {
    int choice;

    if (!(cin >> choice)) {
        cin.clear();
        cin.ignore(numeric_limits<streamsize>::max(), '\n');
        return -1;
    }

    cin.ignore(numeric_limits<streamsize>::max(), '\n');
    return choice;
}

// -----------------------------
// Main program
// -----------------------------
int main() {
    unordered_map<string, Course> courseTable;
    bool dataLoaded = false;

    cout << "Welcome to the ABCU Advising Assistance Program." << endl;

    int choice = 0;

    while (choice != 9) {
        printMenu();
        cout << "Enter your choice: ";

        choice = readMenuChoice();

        if (choice == -1) {
            cout << "Error: Please enter a valid menu number." << endl;
            continue;
        }

        if (choice < 0) {
            cout << "Error: " << choice << " is not a valid option." << endl;
            continue;
        }

        if (choice == 1) {
            cout << "Enter the file name that contains the course data: ";
            string fileName;
            getline(cin, fileName);

            if (loadCourses(fileName, courseTable)) {
                dataLoaded = true;
                cout << "Course data loaded successfully." << endl;
            } else {
                dataLoaded = false;
                cout << "Course data was not loaded. Please try again." << endl;
            }

        } else if (choice == 2) {
            if (!dataLoaded) {
                cout << "Error: You must load the data first (Option 1)." << endl;
            } else {
                cout << endl;
                cout << "Course List (Alphanumeric Order):" << endl;
                printCourseList(courseTable);
            }

        } else if (choice == 3) {
            if (!dataLoaded) {
                cout << "Error: You must load the data first (Option 1)." << endl;
            } else {
                cout << "Enter the course number: ";
                string courseNumber;
                getline(cin, courseNumber);

                cout << endl;
                printCourseInfo(courseTable, courseNumber);
            }

        } else if (choice == 9) {
            cout << "Exiting program. Goodbye." << endl;

        } else {
            cout << "Error: " << choice << " is not a valid option." << endl;
        }
    }

    return 0;
}
