#pragma once

#include <cstdint>
#include <vector>

// Minesweeper board logic, free of Qt so it can be tested headlessly.
class Minefield
{
public:
    enum class State { Playing, Won, Lost };

    struct Square {
        bool mine = false;
        bool revealed = false;
        bool flagged = false;
        int neighbours = 0; // adjacent mines, valid once mines are placed
    };

    Minefield(int width, int height, int mines);

    // Asks for a board that never needs a guess (GHUB-0446). It counts until
    // the first dig, which is what lays the mines. `tries` is for a test.
    void askNoGuess(bool on, int tries = -1);
    bool noGuessAsked() const { return m_noGuessAsked; }
    // Whether this board is one: always false before the mines are laid, and
    // false after when none was found within the search's limit.
    bool noGuess() const { return m_noGuess; }
    bool minesPlaced() const { return m_minesPlaced; }

    int width() const { return m_width; }
    int height() const { return m_height; }
    int mines() const { return m_mines; }
    State state() const { return m_state; }

    const Square& at(int row, int col) const { return m_squares[row * m_width + col]; }
    bool inBounds(int row, int col) const
    {
        return row >= 0 && row < m_height && col >= 0 && col < m_width;
    }

    int flagCount() const;
    // Mines left to find, by the player's own reckoning: total minus flags.
    int minesRemaining() const { return m_mines - flagCount(); }

    // Each of these three returns whether it changed the board, which is what
    // the view sounds a click on (GHUB-0209): a click that does nothing stays
    // silent, so the sound itself says the click worked.

    // Uncovers a square, cascading through blank areas. The first reveal of a
    // game lays the mines, so the opening click is never fatal.
    bool reveal(int row, int col);
    bool toggleFlag(int row, int col);

    // Uncovers every unflagged neighbour of an already-revealed square whose
    // flag count matches its number — the usual middle-click shortcut.
    bool chord(int row, int col);


    // A game in progress, for saving: the squares in row-major order. The
    // neighbour counts are deliberately not part of that — restore() works them
    // out from the mines again, so a saved board cannot disagree with itself
    // about what a number means.
    const std::vector<Square>& squares() const { return m_squares; }
    // Takes a board back, mines already laid. Refuses one that is the wrong
    // size, carries the wrong number of mines, holds a square that is both dug
    // and flagged; this field is left untouched when it does. A board with
    // nothing left to dig is accepted as Won, and the caller checks state().
    // `noGuess` is what noGuess() said when it was saved.
    bool restore(std::vector<Square> squares, bool noGuess = false);

private:
    void placeMines(int safeRow, int safeCol);
    void countNeighbours();
    void revealFrom(int row, int col);
    void checkWin();

    Square& square(int row, int col) { return m_squares[row * m_width + col]; }

    int m_width;
    int m_height;
    int m_mines;
    bool m_minesPlaced = false;
    bool m_noGuessAsked = false;
    bool m_noGuess = false;
    int m_noGuessTries = -1;
    State m_state = State::Playing;
    std::vector<Square> m_squares;
    std::uint32_t m_seed;
};
