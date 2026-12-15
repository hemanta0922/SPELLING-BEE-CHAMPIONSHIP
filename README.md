# Spelling Bee — DSA Solver & Fairness Analyzer

A comprehensive C++ Data Structures and Algorithms (DSA) project designed to simulate the **Spelling Bee** word puzzle, generate valid word lists using efficient search structures, and analyze the fairness and scoring balance of different letter combinations.

## 📋 Overview

In the Spelling Bee puzzle, players are given 7 unique letters—one mandatory "center" letter and six outer letters—and must form as many valid words as possible of at least 4 letters using only the given set. 

This project implements the core game mechanics alongside an algorithmic analyzer (`fairness_results.txt`) to evaluate puzzle configurations based on total possible words, pangram availability, and maximum achievable scores.

## ✨ Features

- **Efficient Dictionary Lookup & Traversal:** Uses optimized data structures (such as Tries, Hash Sets, or Bitmasks) to rapidly filter and validate dictionary words against the 7-letter constraint.
- **Interactive Gameplay & Solver:** Allows users to play the Spelling Bee game directly in the terminal or automatically generate all valid words and pangrams for a given board.
- **Puzzle Fairness Analysis:** Evaluates different letter combinations and exports detailed statistical metrics (word counts, score distributions, and pangram frequencies) to `fairness_results.txt`.
- **Cross-Platform C++ Implementation:** Written in standard C++ with zero external dependencies.

## 📂 Repository Structure

```text
Project_DSA/
├── .vscode/                  # VS Code compiler, debugger, and IntelliSense configs
│   ├── c_cpp_properties.json
│   ├── launch.json
│   └── settings.json
├── spelling_bee.cpp          # Core C++ source code (DSA logic, solver, & analyzer)
├── fairness_results.txt      # Output log containing puzzle fairness metrics & evaluations
├── spelling_bee.exe          # Pre-compiled Windows executable
└── a.exe                     # Default compiler output executable
```

*(Note: If you are pushing this to GitHub, it is recommended to add `*.exe` and `.vscode/` to a `.gitignore` file to keep the repository clean.)*

## 🚀 Getting Started

### Prerequisites

- A C++ compiler supporting C++11 or later (e.g., `g++`, `clang++`, or MSVC).

### Compilation & Execution

1. **Clone the repository:**
   ```bash
   git clone https://github.com/yourusername/Project_DSA.git
   cd Project_DSA
   ```

2. **Compile the source code:**
   ```bash
   g++ -O2 -std=c++17 spelling_bee.cpp -o spelling_bee
   ```

3. **Run the executable:**
   - **Linux / macOS:**
     ```bash
     ./spelling_bee
     ```
   - **Windows:**
     ```cmd
     spelling_bee.exe
     ```

## 📊 Fairness Analysis (`fairness_results.txt`)

The analytical module tests various 7-letter combinations to ensure generated puzzles are neither overly trivial nor impossibly difficult. The results logged in `fairness_results.txt` typically assess:
- **Valid Word Count:** Total words solvable from the 7-letter pool.
- **Pangram Count:** Number of words utilizing all 7 unique letters.
- **Score Distribution:** Total available points and threshold tiers (e.g., Good, Great, Genius).

## 🛠️ Built With

- **Language:** C++
- **IDE Configuration:** Visual Studio Code

## 📄 License

This project is open-source and available under the [MIT License](LICENSE).
