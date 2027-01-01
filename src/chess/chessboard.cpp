#include "chessboard.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdlib>

namespace chess {

namespace {

// Direction tables. Every piece except the pawn moves along one of these,
// either one step (knight, king) or until something blocks it.
constexpr int kKnightDirs[8][2] = { { -2, -1 }, { -2, 1 }, { -1, -2 }, { -1, 2 },
                                    { 1, -2 },  { 1, 2 },  { 2, -1 },  { 2, 1 } };
constexpr int kBishopDirs[4][2] = { { -1, -1 }, { -1, 1 }, { 1, -1 }, { 1, 1 } };
constexpr int kRookDirs[4][2] = { { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 } };
constexpr int kRoyalDirs[8][2] = { { -1, -1 }, { -1, 0 }, { -1, 1 }, { 0, -1 },
                                   { 0, 1 },   { 1, -1 }, { 1, 0 },  { 1, 1 } };

// White's pawns move up the screen, towards row 0.
constexpr int forward(Colour c) { return c == Colour::White ? -1 : 1; }
constexpr int homeRank(Colour c) { return c == Colour::White ? 7 : 0; }
constexpr int pawnRank(Colour c) { return c == Colour::White ? 6 : 1; }
constexpr int promotionRank(Colour c) { return c == Colour::White ? 0 : 7; }

char letterFor(Piece p)
{
    char c = '?';
    switch (p.type) {
    case PieceType::Pawn:   c = 'p'; break;
    case PieceType::Knight: c = 'n'; break;
    case PieceType::Bishop: c = 'b'; break;
    case PieceType::Rook:   c = 'r'; break;
    case PieceType::Queen:  c = 'q'; break;
    case PieceType::King:   c = 'k'; break;
    case PieceType::None:   return ' ';
    }
    return p.colour == Colour::White ? char(std::toupper(static_cast<unsigned char>(c))) : c;
}

PieceType typeForLetter(char c)
{
    switch (std::tolower(static_cast<unsigned char>(c))) {
    case 'p': return PieceType::Pawn;
    case 'n': return PieceType::Knight;
    case 'b': return PieceType::Bishop;
    case 'r': return PieceType::Rook;
    case 'q': return PieceType::Queen;
    case 'k': return PieceType::King;
    default:  return PieceType::None;
    }
}

std::vector<std::string> splitFields(const std::string& text)
{
    std::vector<std::string> out;
    std::string current;
    for (char c : text) {
        if (c == ' ' || c == '\t') {
            if (!current.empty())
                out.push_back(current);
            current.clear();
        } else {
            current += c;
        }
    }
    if (!current.empty())
        out.push_back(current);
    return out;
}

} // namespace

std::string squareName(Square s)
{
    if (!s.valid())
        return "-";
    std::string out;
    out += char('a' + s.col);
    out += char('0' + (kRanks - s.row));
    return out;
}

// ---------------------------------------------------------------------------
// Position
// ---------------------------------------------------------------------------

void Board::reset()
{
    setFromFen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"); // untranslated: FEN
}

namespace {

// One numeric FEN field, bounded. std::atoi cannot report failure and cannot be
// bounded, and both matter here: see the halfmove clock below.
int numericField(const std::string& text, int low, int high, int fallback)
{
    int value = 0;
    const char* const first = text.data();
    const char* const last = first + text.size();
    const auto [ptr, ec] = std::from_chars(first, last, value);
    if (ec != std::errc {} || ptr != last)
        return fallback;
    return std::clamp(value, low, high);
}

} // namespace

bool Board::setFromFen(const std::string& fen)
{
    const std::vector<std::string> fields = splitFields(fen);
    if (fields.size() < 2)
        return false;

    std::array<Piece, kSquares> cells {};
    int row = 0;
    int col = 0;
    for (char c : fields[0]) {
        if (c == '/') {
            if (col != kFiles)
                return false;
            ++row;
            col = 0;
            continue;
        }
        if (c >= '1' && c <= '8') {
            col += c - '0';
            if (col > kFiles)
                return false;
            continue;
        }
        const PieceType type = typeForLetter(c);
        if (type == PieceType::None || row >= kRanks || col >= kFiles)
            return false;
        const Colour side = std::isupper(static_cast<unsigned char>(c)) ? Colour::White
                                                                        : Colour::Black;
        cells[row * kFiles + col] = { type, side };
        ++col;
    }
    if (row != kRanks - 1 || col != kFiles)
        return false;

    // Exactly one king a side. The geometry above says the letters fit the
    // board; it says nothing about whether they make a POSITION, and a board
    // with no black king can never be checkmate -- so a game derived from a bad
    // FEN would run for ever with the engine unable to see the end of it.
    int kings[2] = { 0, 0 };
    for (const Piece& p : cells)
        if (p.type == PieceType::King)
            ++kings[int(p.colour)];
    if (kings[0] != 1 || kings[1] != 1)
        return false;

    // Everything below lands on a CANDIDATE rather than on this board, so a FEN
    // refused at the last test leaves the position already loaded alone -- the
    // rule every restoreState() here follows.
    // COPIED, never default-constructed: Board() calls reset(), and reset()
    // calls this function. A fresh one here recurses until the stack runs out.
    // Every field below is overwritten, so what it starts from does not matter.
    Board candidate = *this;
    candidate.m_cells = cells;
    const bool white = fields[1] == "w"; // untranslated: FEN
    const bool black = fields[1] == "b"; // untranslated: FEN
    if (!white && !black)
        return false;
    candidate.m_toMove = black ? Colour::Black : Colour::White;

    const std::string rights = fields.size() > 2 ? fields[2] : "-";
    candidate.m_castle[0][0] = rights.find('K') != std::string::npos;
    candidate.m_castle[0][1] = rights.find('Q') != std::string::npos;
    candidate.m_castle[1][0] = rights.find('k') != std::string::npos;
    candidate.m_castle[1][1] = rights.find('q') != std::string::npos;

    // An en passant square sits behind a pawn that has just double-stepped:
    // the sixth rank with White to move, the third with Black. Any other is
    // a position no game reaches, and apply() would clear whatever stood
    // beside it, a king included.
    candidate.m_ep = { -1, -1 };
    if (fields.size() > 3 && fields[3] != "-") {
        if (fields[3].size() != 2)
            return false;
        const int epCol = fields[3][0] - 'a';
        const int epRow = kRanks - (fields[3][1] - '0');
        const int wantRow = candidate.m_toMove == Colour::White ? 2 : 5;
        if (!Square { epRow, epCol }.valid() || epRow != wantRow)
            return false;
        const int pawnRow = epRow + (candidate.m_toMove == Colour::White ? 1 : -1);
        const Piece pawn = candidate.at(pawnRow, epCol);
        if (!candidate.at(epRow, epCol).empty() || pawn.type != PieceType::Pawn || !pawn.is(other(candidate.m_toMove)))
            return false;
        candidate.m_ep = { epRow, epCol };
    }

    // Bounded, and not through atoi. That answers 0 for anything it cannot read
    // and has no bound at all, so a NEGATIVE halfmove clock walked straight in
    // and could never climb to the hundred the fifty-move draw needs -- turning
    // that rule off with nothing to say so.
    candidate.m_halfmove = fields.size() > 4 ? numericField(fields[4], 0, 9999, 0) : 0;
    candidate.m_fullmove = fields.size() > 5 ? numericField(fields[5], 1, 9999, 1) : 1;

    for (int i = 0; i < kSquares; ++i)
        if (cells[std::size_t(i)].type == PieceType::King)
            candidate.m_king[int(cells[std::size_t(i)].colour)] = { i / kFiles, i % kFiles };

    // The side that is NOT to move must not be in check: it would mean the
    // player who just moved had left their own king attacked, which is not a
    // position the rules can reach.
    if (candidate.inCheck(other(candidate.m_toMove)))
        return false;

    *this = candidate;
    return true;
}

std::string Board::positionKey() const
{
    std::string out;
    for (int row = 0; row < kRanks; ++row) {
        int gap = 0;
        for (int col = 0; col < kFiles; ++col) {
            const Piece p = at(row, col);
            if (p.empty()) {
                ++gap;
                continue;
            }
            if (gap) {
                out += char('0' + gap);
                gap = 0;
            }
            out += letterFor(p);
        }
        if (gap)
            out += char('0' + gap);
        if (row != kRanks - 1)
            out += '/';
    }

    out += m_toMove == Colour::White ? " w "  // untranslated: FEN
                                     : " b "; // untranslated: FEN
    std::string rights;
    if (m_castle[0][0]) rights += 'K';
    if (m_castle[0][1]) rights += 'Q';
    if (m_castle[1][0]) rights += 'k';
    if (m_castle[1][1]) rights += 'q';
    out += rights.empty() ? "-" : rights;
    out += ' ';
    // Only a capture that can really be made tells two positions apart
    // (FIDE 9.2): a pinned pawn beside the double step offers none.
    out += squareName(enPassantCapturable() ? m_ep : Square { -1, -1 });
    return out;
}

bool Board::enPassantCapturable() const
{
    if (!m_ep.valid())
        return false;
    const int fromRow = m_ep.row + (m_toMove == Colour::White ? 1 : -1);
    for (int dc : { -1, 1 }) {
        const Square from { fromRow, m_ep.col + dc };
        if (!from.valid())
            continue;
        const Piece p = at(from);
        if (!(p.is(m_toMove) && p.type == PieceType::Pawn))
            continue;
        Move take { from, m_ep };
        take.enPassant = true;
        Board next = *this;
        next.apply(take);
        if (!next.inCheck(m_toMove))
            return true;
    }
    return false;
}

std::string Board::fen() const
{
    return positionKey() + " " + std::to_string(m_halfmove) + " " + std::to_string(m_fullmove);
}

int Board::pieceCount(Colour c) const
{
    int n = 0;
    for (const Piece& p : m_cells)
        if (p.is(c))
            ++n;
    return n;
}

int Board::material(Colour c) const
{
    static constexpr int kValue[] = { 0, 1, 3, 3, 5, 9, 0 };
    int total = 0;
    for (const Piece& p : m_cells)
        if (p.is(c))
            total += kValue[int(p.type)];
    return total;
}

Square Board::kingSquare(Colour c) const
{
    return m_king[int(c)];
}

// ---------------------------------------------------------------------------
// Attacks
// ---------------------------------------------------------------------------

bool Board::squareAttacked(Square s, Colour by) const
{
    if (!s.valid())
        return false;

    // Pawns. A white pawn stands one row *below* what it attacks.
    const int pawnRow = s.row - forward(by);
    for (int dc : { -1, 1 }) {
        const Square from { pawnRow, s.col + dc };
        if (from.valid()) {
            const Piece p = at(from);
            if (p.is(by) && p.type == PieceType::Pawn)
                return true;
        }
    }

    for (const auto& d : kKnightDirs) {
        const Square from { s.row + d[0], s.col + d[1] };
        if (!from.valid())
            continue;
        const Piece p = at(from);
        if (p.is(by) && p.type == PieceType::Knight)
            return true;
    }

    for (const auto& d : kRoyalDirs) {
        const Square from { s.row + d[0], s.col + d[1] };
        if (!from.valid())
            continue;
        const Piece p = at(from);
        if (p.is(by) && p.type == PieceType::King)
            return true;
    }

    // Sliding pieces: walk out from the square until something blocks.
    const auto scan = [&](const int (*dirs)[2], int count, PieceType straight) {
        for (int i = 0; i < count; ++i) {
            int row = s.row + dirs[i][0];
            int col = s.col + dirs[i][1];
            while (Square { row, col }.valid()) {
                const Piece p = at(row, col);
                if (!p.empty()) {
                    if (p.is(by) && (p.type == straight || p.type == PieceType::Queen))
                        return true;
                    break;
                }
                row += dirs[i][0];
                col += dirs[i][1];
            }
        }
        return false;
    };

    return scan(kBishopDirs, 4, PieceType::Bishop) || scan(kRookDirs, 4, PieceType::Rook);
}

bool Board::inCheck(Colour c) const
{
    const Square king = kingSquare(c);
    return king.valid() && squareAttacked(king, other(c));
}

// ---------------------------------------------------------------------------
// Move generation
// ---------------------------------------------------------------------------

void Board::addStepMoves(Square from, Colour c, const int (*dirs)[2], int count, bool sliding,
                         std::vector<Move>& out) const
{
    for (int i = 0; i < count; ++i) {
        int row = from.row + dirs[i][0];
        int col = from.col + dirs[i][1];
        while (Square { row, col }.valid()) {
            const Piece target = at(row, col);
            if (target.is(c))
                break;
            out.push_back({ from, { row, col } });
            if (!target.empty() || !sliding)
                break;
            row += dirs[i][0];
            col += dirs[i][1];
        }
    }
}

void Board::addPawnMoves(Square from, Colour c, std::vector<Move>& out) const
{
    const int dr = forward(c);
    const auto push = [&](Square to, bool enPassant) {
        if (to.row == promotionRank(c)) {
            for (PieceType promo : { PieceType::Queen, PieceType::Rook, PieceType::Bishop,
                                     PieceType::Knight })
                out.push_back({ from, to, promo, false, false });
        } else {
            out.push_back({ from, to, PieceType::None, enPassant, false });
        }
    };

    const Square ahead { from.row + dr, from.col };
    if (ahead.valid() && at(ahead).empty()) {
        push(ahead, false);
        const Square twoAhead { from.row + 2 * dr, from.col };
        if (from.row == pawnRank(c) && twoAhead.valid() && at(twoAhead).empty())
            out.push_back({ from, twoAhead });
    }

    for (int dc : { -1, 1 }) {
        const Square to { from.row + dr, from.col + dc };
        if (!to.valid())
            continue;
        if (at(to).is(other(c)))
            push(to, false);
        else if (to == m_ep && at(to).empty())
            push(to, true);
    }
}

void Board::addCastlingMoves(Colour c, std::vector<Move>& out) const
{
    const int row = homeRank(c);
    const Square king { row, 4 };
    if (!(at(king).is(c) && at(king).type == PieceType::King))
        return;
    // Castling out of check is illegal, and it is cheaper to ask once here
    // than per side.
    if (squareAttacked(king, other(c)))
        return;

    // { files that must be empty, the file the king crosses, the file the
    //   king lands on }; the rook's file is castleRookFiles().
    struct Side { int emptyFrom; int emptyTo; int crossCol; int kingCol; };
    const Side sides[2] = { { 5, 6, 5, 6 }, { 1, 3, 3, 2 } };

    for (int i = 0; i < 2; ++i) {
        if (!m_castle[int(c)][i])
            continue;
        const Side& s = sides[i];
        const Piece rook = at(row, castleRookFiles(i == 0).from);
        if (!(rook.is(c) && rook.type == PieceType::Rook))
            continue;

        bool clear = true;
        for (int col = s.emptyFrom; col <= s.emptyTo && clear; ++col)
            clear = at(row, col).empty();
        if (!clear)
            continue;
        // The square the king crosses must be safe; the one it lands on is
        // covered by the legality filter every move goes through.
        if (squareAttacked({ row, s.crossCol }, other(c)))
            continue;

        out.push_back({ king, { row, s.kingCol }, PieceType::None, false, true });
    }
}

std::vector<Move> Board::pseudoMoves(Colour c) const
{
    std::vector<Move> out;
    out.reserve(48);

    for (int row = 0; row < kRanks; ++row) {
        for (int col = 0; col < kFiles; ++col) {
            const Piece p = at(row, col);
            if (!p.is(c))
                continue;
            const Square from { row, col };
            switch (p.type) {
            case PieceType::Pawn:   addPawnMoves(from, c, out); break;
            case PieceType::Knight: addStepMoves(from, c, kKnightDirs, 8, false, out); break;
            case PieceType::Bishop: addStepMoves(from, c, kBishopDirs, 4, true, out); break;
            case PieceType::Rook:   addStepMoves(from, c, kRookDirs, 4, true, out); break;
            case PieceType::Queen:  addStepMoves(from, c, kRoyalDirs, 8, true, out); break;
            case PieceType::King:   addStepMoves(from, c, kRoyalDirs, 8, false, out); break;
            case PieceType::None:   break;
            }
        }
    }

    addCastlingMoves(c, out);
    return out;
}

bool Board::leavesKingSafe(const Move& m, Colour c, Square king, bool checked) const
{
    // Out of check, a move by anything but the king can only uncover an
    // attack along a line through its own square and the king's, so a piece
    // standing on no such line needs no trial (boards-19). En passant also
    // lifts the taken pawn, so it is always tried.
    if (!king.valid())
        return true;
    if (!checked && m.from != king && !m.enPassant) {
        const int dr = m.from.row - king.row;
        const int dc = m.from.col - king.col;
        if (dr != 0 && dc != 0 && std::abs(dr) != std::abs(dc))
            return true;
    }
    Board next = *this;
    next.apply(m);
    return !next.inCheck(c);
}

std::vector<Move> Board::legalMoves(Colour c) const
{
    std::vector<Move> out;
    out.reserve(48);
    const Square king = kingSquare(c);
    const bool checked = king.valid() && squareAttacked(king, other(c));
    for (const Move& m : pseudoMoves(c))
        if (leavesKingSafe(m, c, king, checked))
            out.push_back(m);
    return out;
}

std::vector<Move> Board::legalCaptures(Colour c) const
{
    std::vector<Move> out;
    out.reserve(12);
    const Square king = kingSquare(c);
    const bool checked = king.valid() && squareAttacked(king, other(c));
    for (const Move& m : pseudoMoves(c)) {
        // The cheap test first -- a capture, an en passant or a promotion.
        // Asking it before the board copy is the point.
        if (at(m.to).empty() && !m.enPassant && m.promotion == PieceType::None)
            continue;
        if (leavesKingSafe(m, c, king, checked))
            out.push_back(m);
    }
    return out;
}

void Board::apply(const Move& m)
{
    const Piece mover = at(m.from);
    const Piece taken = at(m.to);
    const bool capture = !taken.empty() || m.enPassant;

    if (m.enPassant)
        set(m.from.row, m.to.col, {});

    if (m.castle) {
        const CastleRookFiles rook = castleRookFiles(m.to.col > m.from.col);
        set(m.from.row, rook.to, at(m.from.row, rook.from));
        set(m.from.row, rook.from, {});
    }

    set(m.from, {});
    set(m.to, m.promotion == PieceType::None ? mover : Piece { m.promotion, mover.colour });
    if (mover.type == PieceType::King)
        m_king[int(mover.colour)] = m.to;
    // No legal move takes a king, but a pseudo-legal one tried for legality
    // could: the side then has no king, as a search of the board would say.
    if (taken.type == PieceType::King)
        m_king[int(taken.colour)] = { -1, -1 };

    // Rights are lost by moving the king or a rook, and by having a rook taken
    // on the square it started from.
    if (mover.type == PieceType::King)
        m_castle[int(mover.colour)][0] = m_castle[int(mover.colour)][1] = false;
    const auto clearRookRight = [&](Square s) {
        for (Colour c : { Colour::White, Colour::Black }) {
            if (s.row != homeRank(c))
                continue;
            if (s.col == castleRookFiles(true).from)
                m_castle[int(c)][0] = false;
            else if (s.col == castleRookFiles(false).from)
                m_castle[int(c)][1] = false;
        }
    };
    if (mover.type == PieceType::Rook)
        clearRookRight(m.from);
    clearRookRight(m.to);

    // A double step only offers en passant when a pawn is actually there to
    // take it, which keeps the position key honest for repetition claims.
    m_ep = { -1, -1 };
    if (mover.type == PieceType::Pawn && std::abs(m.to.row - m.from.row) == 2) {
        const Square skipped { (m.to.row + m.from.row) / 2, m.from.col };
        for (int dc : { -1, 1 }) {
            const Square beside { m.to.row, m.to.col + dc };
            if (!beside.valid())
                continue;
            const Piece p = at(beside);
            if (p.is(other(mover.colour)) && p.type == PieceType::Pawn) {
                m_ep = skipped;
                break;
            }
        }
    }

    m_halfmove = (mover.type == PieceType::Pawn || capture) ? 0 : m_halfmove + 1;
    if (m_toMove == Colour::Black)
        ++m_fullmove;
    m_toMove = other(m_toMove);
}

bool Board::isCheckmate() const
{
    return inCheck(m_toMove) && legalMoves(m_toMove).empty();
}

bool Board::isStalemate() const
{
    return !inCheck(m_toMove) && legalMoves(m_toMove).empty();
}

bool Board::insufficientMaterial() const
{
    int knights = 0;
    int bishops = 0;
    unsigned bishopSquareColours = 0;   // bit 0 = a light bishop, bit 1 = a dark one

    for (int row = 0; row < kRanks; ++row) {
        for (int col = 0; col < kFiles; ++col) {
            switch (at(row, col).type) {
            case PieceType::Pawn:
            case PieceType::Rook:
            case PieceType::Queen:
                return false;
            case PieceType::Knight:
                ++knights;
                break;
            case PieceType::Bishop:
                ++bishops;
                bishopSquareColours |= 1u << unsigned((row + col) % 2);
                break;
            default:
                break;
            }
        }
    }

    if (knights + bishops == 0)     // bare kings
        return true;
    if (knights == 1 && bishops == 0)
        return true;
    // Bishops confined to one colour of square can never deliver mate, however
    // many there are or whoever owns them.
    return knights == 0 && bishopSquareColours != 3u;
}

std::string Board::notation(const Move& m) const
{
    if (m.castle)
        return m.to.col > m.from.col ? "O-O"     // untranslated: castling is written O-O in every language
                                     : "O-O-O";  // untranslated: castling is written O-O in every language

    const Piece mover = at(m.from);
    std::string out;
    if (mover.type != PieceType::Pawn)
        out += char(std::toupper(
            static_cast<unsigned char>(letterFor({ mover.type, Colour::White }))));
    out += squareName(m.from);
    out += (!at(m.to).empty() || m.enPassant) ? 'x' : '-';
    out += squareName(m.to);
    if (m.promotion != PieceType::None) {
        out += '=';
        out += char(std::toupper(
            static_cast<unsigned char>(letterFor({ m.promotion, Colour::White }))));
    }
    return out;
}

// ---------------------------------------------------------------------------
// Game
// ---------------------------------------------------------------------------

void ChessGame::reset()
{
    m_board.reset();
    m_past.clear();
    m_played.clear();
    m_keys.assign(1, m_board.positionKey());
}

bool ChessGame::setFromFen(const std::string& fen)
{
    Board board;
    if (!board.setFromFen(fen))
        return false;
    m_board = board;
    m_past.clear();
    m_played.clear();
    m_keys.assign(1, m_board.positionKey());
    return true;
}

void ChessGame::play(const Move& m)
{
    m_past.push_back(m_board);
    m_played.push_back(m);
    m_board.apply(m);
    m_keys.push_back(m_board.positionKey());
}

bool ChessGame::undo()
{
    if (m_past.empty())
        return false;
    m_board = m_past.back();
    m_past.pop_back();
    m_played.pop_back();
    m_keys.pop_back();
    return true;
}

std::vector<Piece> ChessGame::taken() const
{
    std::vector<Piece> out;
    for (std::size_t i = 0; i < m_played.size(); ++i) {
        const Move& m = m_played[i];
        // A pawn taken in passing stands beside where the taker lands.
        const Piece fallen = m.enPassant ? m_past[i].at(m.from.row, m.to.col) : m_past[i].at(m.to);
        if (!fallen.empty())
            out.push_back(fallen);
    }
    return out;
}

std::string ChessGame::notationAt(std::size_t ply) const
{
    if (ply >= m_played.size())
        return {};
    const Board& after = ply + 1 < m_past.size() ? m_past[ply + 1] : m_board;
    std::string out = m_past[ply].notation(m_played[ply]);
    if (after.inCheck())
        out += after.legalMoves().empty() ? '#' : '+';
    return out;
}

int ChessGame::repetitionCount() const
{
    const std::string& current = m_keys.back();
    return int(std::count(m_keys.begin(), m_keys.end(), current));
}

Result ChessGame::result() const
{
    if (m_board.legalMoves().empty())
        return m_board.inCheck() ? (m_board.toMove() == Colour::White ? Result::BlackWins
                                                                     : Result::WhiteWins)
                                 : Result::Draw;
    return drawReason() != DrawReason::None ? Result::Draw : Result::Playing;
}

DrawReason ChessGame::drawReason() const
{
    // The one place a draw is defined; result() derives Draw from it.
    if (m_board.legalMoves().empty())
        return m_board.inCheck() ? DrawReason::None : DrawReason::Stalemate;
    if (m_board.insufficientMaterial())
        return DrawReason::InsufficientMaterial;
    if (repetitionCount() >= 3)
        return DrawReason::Repetition;
    if (m_board.halfmoveClock() >= 100)
        return DrawReason::FiftyMove;
    return DrawReason::None;
}

} // namespace chess
