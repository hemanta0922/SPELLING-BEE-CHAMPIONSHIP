/*
 * ============================================================================
 *  SPELLING BEE CHAMPIONSHIP
 *  A single-elimination word competition with ordered seeding.
 * ============================================================================
 *
 *  Core idea
 *  ---------
 *  Contestants are paired in rounds. A round must be COMPLETELY FILLED (every
 *  match played, every winner recorded) before the next round starts. This is
 *  exactly the shape of a complete binary tree filled level by level, so the
 *  bracket is stored as an array-based complete binary tree (heap layout):
 *
 *        index 1                      final winner (champion)
 *        index 2, 3                   the two finalists
 *        index 4 .. 7                 semi-final winners
 *        ...
 *        index N .. 2N-1              leaves = starting slots
 *
 *      parent(i) = i / 2      children(i) = 2i and 2i + 1
 *      level r (1 = first round) occupies indices [N >> r, (N >> (r-1)) - 1]
 *
 *  Data structures used and why
 *  ----------------------------
 *   std::vector<int>  (heap layout)   bracket tree, O(1) parent/child access,
 *                                     level-by-level processing is a simple
 *                                     contiguous index range.
 *   std::priority_queue (max-heap)    ranks contestants by rating to assign
 *                                     seeds in O(n log n).
 *   std::deque<std::string> (queue)   per-difficulty word queue so words are
 *                                     not repeated until a tier is exhausted.
 *   std::vector<int> seed order       the permutation that decides who sits in
 *                                     which leaf (the "seeding order").
 *
 *  Build :  g++ -std=c++17 -O2 -Wall -Wextra -o spelling_bee spelling_bee.cpp
 *  Run   :  ./spelling_bee                      (interactive menu)
 *           ./spelling_bee play 16 standard 42  (size, seeding, rng seed)
 *           ./spelling_bee analyze 32 20000     (size, trials)
 * ============================================================================
 */

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <queue>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using RNG = std::mt19937_64;

// ----------------------------------------------------------------------------
//  Contestant
// ----------------------------------------------------------------------------
struct Contestant {
    int id = 0;
    std::string name;
    double skill = 0.0;  // true spelling ability (logit scale); also the rating
    int seed = 0;        // 1 = highest ranked
};

static const char* kFirstNames[64] = {
    "Aarav", "Bella", "Chen",   "Diya",   "Elena", "Farid",  "Grace",  "Hiro",
    "Isha",  "Jamal", "Kavya",  "Liam",   "Maya",  "Noah",   "Olivia", "Priya",
    "Quinn", "Rohan", "Sara",   "Tariq",  "Uma",   "Victor", "Wen",    "Ximena",
    "Yusuf", "Zara",  "Aditi",  "Bruno",  "Carla", "Dev",    "Emma",   "Felix",
    "Gita",  "Hugo",  "Ines",   "Jun",    "Kiran", "Leila",  "Mateo",  "Nisha",
    "Omar",  "Pia",   "Ravi",   "Sofia",  "Tomas", "Usha",   "Vikram", "Wanda",
    "Xavier", "Yara", "Zubin",  "Anika",  "Boris", "Chloe",  "Dmitri", "Esha",
    "Fatima", "Gabriel", "Hana", "Ivan",  "Jia",   "Karan",  "Lucia",  "Mohan"};

static std::string makeName(int i) {
    std::string n = kFirstNames[i % 64];
    if (i >= 64) n += std::to_string(i / 64 + 1);
    return n;
}

// ----------------------------------------------------------------------------
//  Word bank: one queue of words per difficulty tier
// ----------------------------------------------------------------------------
class WordBank {
public:
    explicit WordBank(RNG& rng) : rng_(rng) {
        tiers_ = {
            {"garden", "window", "pencil", "yellow", "rabbit", "basket", "bridge", "candle", "dinner", "flower"},
            {"necessary", "separate", "calendar", "definitely", "occasion", "beautiful", "knowledge", "language", "neighbor", "vacuum"},
            {"conscience", "rhythm", "accommodate", "maintenance", "questionnaire", "embarrass", "millennium", "privilege", "silhouette", "guarantee"},
            {"pharaoh", "bureaucracy", "hypocrisy", "mnemonic", "Mediterranean", "camaraderie", "entrepreneur", "liaison", "bourgeois", "chauffeur"},
            {"chrysanthemum", "onomatopoeia", "pusillanimous", "sesquipedalian", "ophthalmologist", "cacophony", "logorrhea", "prestidigitation", "mellifluous", "idiosyncrasy"}};
        queues_.resize(tiers_.size());
    }

    // Draw the next word for the given round (1-based). Later rounds use harder tiers.
    std::string draw(int round) {
        std::size_t t = std::min<std::size_t>(static_cast<std::size_t>(round - 1), tiers_.size() - 1);
        if (queues_[t].empty()) {
            std::vector<std::string> copy = tiers_[t];
            std::shuffle(copy.begin(), copy.end(), rng_);
            for (auto& w : copy) queues_[t].push_back(w);
        }
        std::string w = queues_[t].front();
        queues_[t].pop_front();
        return w;
    }

private:
    RNG& rng_;
    std::vector<std::vector<std::string>> tiers_;
    std::vector<std::deque<std::string>> queues_;
};

// ----------------------------------------------------------------------------
//  Referee: runs one head-to-head spelling duel (sudden death)
//
//  Both contestants get the same word. If exactly one spells it correctly, that
//  contestant wins. If both are right or both are wrong, a new word is given.
//  P(correct) = 1 / (1 + exp(-(skill - difficulty))).
//  Under this rule the word difficulty cancels out and the win probability is
//  exp(sA) / (exp(sA) + exp(sB)), the Bradley-Terry model.
// ----------------------------------------------------------------------------
class Referee {
public:
    Referee(RNG& rng, WordBank* bank) : rng_(rng), bank_(bank) {}

    static double difficulty(int round) { return -0.5 + 0.4 * (round - 1); }

    // Returns true if contestant a wins.
    bool duel(const Contestant& a, const Contestant& b, int round, std::ostream* log) {
        const double d = difficulty(round);
        for (int w = 1; w <= kMaxWords; ++w) {
            const bool ra = attempt(a, d);
            const bool rb = attempt(b, d);
            if (log) {
                std::string word = bank_ ? bank_->draw(round) : "?";
                *log << "      word " << w << " \"" << word << "\":  " << a.name
                     << (ra ? " correct" : " MISSED") << ",  " << b.name
                     << (rb ? " correct" : " MISSED") << "\n";
            }
            if (ra != rb) return ra;
        }
        return std::uniform_int_distribution<int>(0, 1)(rng_) == 0;  // practically never
    }

private:
    static constexpr int kMaxWords = 200;

    bool attempt(const Contestant& c, double d) {
        const double p = 1.0 / (1.0 + std::exp(-(c.skill - d)));
        return std::uniform_real_distribution<double>(0.0, 1.0)(rng_) < p;
    }

    RNG& rng_;
    WordBank* bank_;
};

// ----------------------------------------------------------------------------
//  Seeding orders
//  A seeding order is a permutation of 1..N listing the seed placed in each
//  leaf slot from left to right. Adjacent slots (0,1), (2,3), ... meet in
//  round 1. Seeds larger than the number of contestants are byes.
// ----------------------------------------------------------------------------
enum class Seeding { Sequential, Random, Standard, Segregated };

static const std::vector<Seeding> kAllSeedings = {Seeding::Sequential, Seeding::Random,
                                                  Seeding::Standard, Seeding::Segregated};

static std::string seedingName(Seeding s) {
    switch (s) {
        case Seeding::Sequential: return "Sequential";
        case Seeding::Random: return "Random";
        case Seeding::Standard: return "Standard";
        case Seeding::Segregated: return "Segregated";
    }
    return "?";
}

static bool parseSeeding(const std::string& text, Seeding& out) {
    std::string t;
    for (char c : text) t += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    for (Seeding s : kAllSeedings) {
        std::string n = seedingName(s);
        for (char& c : n) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (n == t) {
            out = s;
            return true;
        }
    }
    return false;
}

static int nextPow2(int n) {
    int p = 2;
    while (p < n) p <<= 1;
    return p;
}

// 1v2, 3v4, 5v6 ... (naive ordered placement)
static std::vector<int> sequentialOrder(int N) {
    std::vector<int> v(N);
    std::iota(v.begin(), v.end(), 1);
    return v;
}

// Standard tournament seeding: 1vN, 2v(N-1), ... with seeds 1 and 2 on opposite
// halves. Built by repeated doubling: every seed s is followed by (2*size+1 - s).
static std::vector<int> standardOrder(int N) {
    std::vector<int> order{1};
    while (static_cast<int>(order.size()) < N) {
        const int size = static_cast<int>(order.size());
        std::vector<int> next;
        next.reserve(order.size() * 2);
        for (int s : order) {
            next.push_back(s);
            next.push_back(2 * size + 1 - s);
        }
        order.swap(next);
    }
    return order;
}

// Strongest half of the field in the left half of the bracket, weakest half in
// the right half, each half internally arranged with standard seeding.
static std::vector<int> segregatedOrder(int N) {
    const int half = N / 2;
    std::vector<int> inner = standardOrder(half);
    std::vector<int> order = inner;
    for (int s : inner) order.push_back(s + half);
    return order;
}

static std::vector<int> makeSeedOrder(Seeding s, int N, RNG& rng) {
    switch (s) {
        case Seeding::Sequential: return sequentialOrder(N);
        case Seeding::Standard: return standardOrder(N);
        case Seeding::Segregated: return segregatedOrder(N);
        case Seeding::Random: {
            std::vector<int> v = sequentialOrder(N);
            std::shuffle(v.begin(), v.end(), rng);
            return v;
        }
    }
    return {};
}

// ----------------------------------------------------------------------------
//  Field generation: priority queue (max-heap) assigns seeds by rating
// ----------------------------------------------------------------------------
static std::vector<Contestant> makeField(int n, RNG& rng) {
    std::normal_distribution<double> dist(0.0, 1.0);
    std::vector<Contestant> raw(n);
    std::priority_queue<std::pair<double, int>> heap;  // largest skill on top
    for (int i = 0; i < n; ++i) {
        raw[i].id = i;
        raw[i].name = makeName(i);
        raw[i].skill = dist(rng);
        heap.push({raw[i].skill, i});
    }
    std::vector<Contestant> ranked;
    ranked.reserve(n);
    int seed = 1;
    while (!heap.empty()) {
        int idx = heap.top().second;
        heap.pop();
        raw[idx].seed = seed++;
        ranked.push_back(raw[idx]);  // ranked[k] has seed k + 1
    }
    return ranked;
}

// ----------------------------------------------------------------------------
//  Bracket: array-based complete binary tree, filled one round at a time
// ----------------------------------------------------------------------------
struct Outcome {
    int champion = -1;                 // index into field (seed - 1)
    int finalistA = -1, finalistB = -1;
    std::vector<int> roundsAdvanced;   // per contestant, byes count as advancing
};

class Bracket {
public:
    static constexpr int kBye = -1;
    static constexpr int kEmpty = -2;

    Bracket(const std::vector<Contestant>& field, const std::vector<int>& seedOrder)
        : field_(field), n_(static_cast<int>(field.size())) {
        if (n_ < 2) throw std::invalid_argument("need at least two contestants");
        leaves_ = nextPow2(n_);
        rounds_ = 0;
        for (int p = leaves_; p > 1; p >>= 1) ++rounds_;
        if (static_cast<int>(seedOrder.size()) != leaves_)
            throw std::invalid_argument("seed order has wrong length");
        std::vector<char> seen(leaves_ + 1, 0);
        for (int s : seedOrder) {
            if (s < 1 || s > leaves_ || seen[s]) throw std::invalid_argument("seed order is not a permutation");
            seen[s] = 1;
        }
        tree_.assign(2 * leaves_, kEmpty);
        for (int j = 0; j < leaves_; ++j) {
            const int s = seedOrder[j];
            tree_[leaves_ + j] = (s <= n_) ? s - 1 : kBye;
        }
    }

    int rounds() const { return rounds_; }

    // Plays all rounds. A round is finished completely before the next begins.
    Outcome run(Referee& ref, std::ostream* log) {
        Outcome out;
        out.roundsAdvanced.assign(n_, 0);
        for (int r = 1; r <= rounds_; ++r) {
            const int lo = leaves_ >> r;
            const int hi = (leaves_ >> (r - 1)) - 1;
            if (r == rounds_) {
                out.finalistA = tree_[2];
                out.finalistB = tree_[3];
            }
            if (log) *log << "\n=== " << roundName(r) << " ===\n";
            int match = 0;
            for (int i = lo; i <= hi; ++i) {
                const int a = tree_[2 * i];
                const int b = tree_[2 * i + 1];
                if (a == kEmpty || b == kEmpty)
                    throw std::logic_error("previous round was not completely filled");
                ++match;
                int winner;
                if (a == kBye && b == kBye) {
                    winner = kBye;
                } else if (a == kBye || b == kBye) {
                    winner = (a == kBye) ? b : a;
                    if (log)
                        *log << "  Match " << match << ": " << label(winner) << " receives a bye\n";
                } else {
                    if (log)
                        *log << "  Match " << match << ": " << label(a) << "  vs  " << label(b) << "\n";
                    const bool aWins = ref.duel(field_[a], field_[b], r, log);
                    winner = aWins ? a : b;
                    if (log)
                        *log << "    -> " << field_[winner].name
                             << (r == rounds_ ? " wins the championship\n" : " advances\n");
                }
                tree_[i] = winner;
                if (winner != kBye) ++out.roundsAdvanced[winner];
            }
            for (int i = lo; i <= hi; ++i)
                if (tree_[i] == kEmpty) throw std::logic_error("round left unfilled");
        }
        out.champion = tree_[1];
        return out;
    }

    // First-round pairings, for display.
    void printLayout(std::ostream& os) const {
        os << "First-round pairings (left to right in the bracket):\n";
        for (int j = 0; j < leaves_; j += 2) {
            os << "  " << std::setw(2) << (j / 2 + 1) << ".  " << label(tree_[leaves_ + j])
               << "  vs  " << label(tree_[leaves_ + j + 1]) << "\n";
        }
    }

private:
    std::string label(int idx) const {
        if (idx == kBye) return "BYE";
        std::ostringstream ss;
        ss << "(#" << field_[idx].seed << ") " << field_[idx].name;
        return ss.str();
    }

    std::string roundName(int r) const {
        const int left = rounds_ - r;
        if (left == 0) return "FINAL";
        if (left == 1) return "SEMI-FINALS";
        if (left == 2) return "QUARTER-FINALS";
        return "ROUND " + std::to_string(r);
    }

    const std::vector<Contestant>& field_;
    int n_;
    int leaves_ = 0;
    int rounds_ = 0;
    std::vector<int> tree_;  // 1-indexed complete binary tree in array form
};

constexpr int Bracket::kBye;
constexpr int Bracket::kEmpty;

// ----------------------------------------------------------------------------
//  Play one tournament with commentary
// ----------------------------------------------------------------------------
static void playTournament(int n, Seeding seeding, std::uint64_t seed) {
    RNG rng(seed);
    WordBank bank(rng);
    Referee ref(rng, &bank);
    std::vector<Contestant> field = makeField(n, rng);
    const int N = nextPow2(n);
    std::vector<int> order = makeSeedOrder(seeding, N, rng);

    std::cout << "\nSPELLING BEE CHAMPIONSHIP\n";
    std::cout << "Contestants: " << n << "   Bracket slots: " << N << "   Seeding: "
              << seedingName(seeding) << "   RNG seed: " << seed << "\n\n";
    std::cout << "Seed list (rating in brackets):\n";
    for (const auto& c : field)
        std::cout << "  #" << std::setw(2) << c.seed << "  " << std::setw(10) << std::left << c.name
                  << std::right << " [" << std::fixed << std::setprecision(2) << c.skill << "]\n";
    std::cout << "\n";

    Bracket bracket(field, order);
    bracket.printLayout(std::cout);
    Outcome out = bracket.run(ref, &std::cout);

    std::cout << "\n=== RESULT ===\n";
    std::cout << "Champion  : (#" << field[out.champion].seed << ") " << field[out.champion].name << "\n";
    const int runner = (out.finalistA == out.champion) ? out.finalistB : out.finalistA;
    std::cout << "Runner-up : (#" << field[runner].seed << ") " << field[runner].name << "\n\n";

    std::vector<int> idx(n);
    std::iota(idx.begin(), idx.end(), 0);
    std::stable_sort(idx.begin(), idx.end(), [&](int x, int y) {
        return out.roundsAdvanced[x] > out.roundsAdvanced[y];
    });
    std::cout << "Final standings (by rounds advanced):\n";
    const int show = std::min(n, 8);
    for (int k = 0; k < show; ++k)
        std::cout << "  " << (k + 1) << ".  (#" << field[idx[k]].seed << ") " << field[idx[k]].name
                  << "   rounds advanced: " << out.roundsAdvanced[idx[k]] << "\n";
}

// ----------------------------------------------------------------------------
//  Fairness analysis
// ----------------------------------------------------------------------------

// Schedule score: fraction of seed pairs (i < j) for which the better seed i
// faces a weaker (higher numbered) first-round opponent than seed j does.
// 1.0 = perfectly monotone reward for rank, about 0.5 = no relationship.
static double scheduleScore(const std::vector<int>& order, int n) {
    std::vector<int> opp(n + 1, 0);
    for (std::size_t j = 0; j + 1 < order.size(); j += 2) {
        const int a = order[j], b = order[j + 1];
        if (a <= n) opp[a] = b;
        if (b <= n) opp[b] = a;
    }
    long good = 0, total = 0;
    for (int i = 1; i <= n; ++i)
        for (int j = i + 1; j <= n; ++j) {
            ++total;
            if (opp[i] > opp[j]) ++good;
        }
    return total ? static_cast<double>(good) / static_cast<double>(total) : 1.0;
}

// Half imbalance: |sum of seed numbers in left half - right half| / total sum.
// 0 means both halves of the bracket have identical total seed numbers.
static double halfImbalance(const std::vector<int>& order) {
    const std::size_t N = order.size();
    long left = 0, right = 0;
    for (std::size_t j = 0; j < N; ++j) (j < N / 2 ? left : right) += order[j];
    const double total = static_cast<double>(N) * (static_cast<double>(N) + 1.0) / 2.0;
    return std::fabs(static_cast<double>(left - right)) / total;
}

static double pearson(const std::vector<double>& x, const std::vector<double>& y) {
    const std::size_t n = x.size();
    double mx = 0, my = 0;
    for (std::size_t i = 0; i < n; ++i) {
        mx += x[i];
        my += y[i];
    }
    mx /= static_cast<double>(n);
    my /= static_cast<double>(n);
    double sxy = 0, sxx = 0, syy = 0;
    for (std::size_t i = 0; i < n; ++i) {
        sxy += (x[i] - mx) * (y[i] - my);
        sxx += (x[i] - mx) * (x[i] - mx);
        syy += (y[i] - my) * (y[i] - my);
    }
    if (sxx <= 0 || syy <= 0) return 0.0;
    return sxy / std::sqrt(sxx * syy);
}

struct Stats {
    long trials = 0;
    long seed1Titles = 0, topQuarterTitles = 0, top2Finals = 0, leftTitles = 0;
    double sumChampSeed = 0, sumCorr = 0, sumSched = 0, sumImbalance = 0;
    std::vector<long> titlesBySeed;
};

static void runAnalysis(int n, int trials, std::uint64_t rngSeed) {
    RNG rng(rngSeed);
    Referee ref(rng, nullptr);
    const int N = nextPow2(n);
    const int quarter = (n + 3) / 4;
    std::vector<Stats> stats(kAllSeedings.size());
    for (auto& s : stats) s.titlesBySeed.assign(n + 1, 0);

    for (int t = 0; t < trials; ++t) {
        // Same field for every seeding in a trial (common random numbers).
        std::vector<Contestant> field = makeField(n, rng);
        for (std::size_t k = 0; k < kAllSeedings.size(); ++k) {
            std::vector<int> order = makeSeedOrder(kAllSeedings[k], N, rng);
            Bracket br(field, order);
            Outcome o = br.run(ref, nullptr);
            Stats& st = stats[k];
            ++st.trials;
            const int champSeed = o.champion + 1;
            st.titlesBySeed[champSeed]++;
            if (champSeed == 1) ++st.seed1Titles;
            if (champSeed <= quarter) ++st.topQuarterTitles;
            const bool top2 = (o.finalistA == 0 && o.finalistB == 1) || (o.finalistA == 1 && o.finalistB == 0);
            if (top2) ++st.top2Finals;
            st.sumChampSeed += champSeed;
            for (int j = 0; j < N; ++j)
                if (order[j] == champSeed) {
                    if (j < N / 2) ++st.leftTitles;
                    break;
                }
            std::vector<double> xs(n), ys(n);
            for (int i = 0; i < n; ++i) {
                xs[i] = static_cast<double>(n - i);  // strength: seed 1 has the largest value
                ys[i] = o.roundsAdvanced[i];
            }
            st.sumCorr += pearson(xs, ys);
            st.sumSched += scheduleScore(order, n);
            st.sumImbalance += halfImbalance(order);
        }
    }

    auto pct = [](long a, long b) { return 100.0 * static_cast<double>(a) / static_cast<double>(b); };
    std::cout << "\nFAIRNESS ANALYSIS   contestants = " << n << "   bracket slots = " << N
              << "   trials = " << trials << "   rng seed = " << rngSeed << "\n\n";
    std::cout << std::left << std::setw(12) << "Seeding" << std::right << std::setw(9) << "Seed1%"
              << std::setw(9) << "TopQ%" << std::setw(9) << "S1&S2%" << std::setw(10) << "MeanChamp"
              << std::setw(9) << "MeritR" << std::setw(9) << "Sched" << std::setw(9) << "HalfImb%"
              << std::setw(9) << "LeftT%" << "\n";
    std::cout << std::string(85, '-') << "\n";
    std::cout << std::fixed;
    for (std::size_t k = 0; k < kAllSeedings.size(); ++k) {
        const Stats& s = stats[k];
        std::cout << std::left << std::setw(12) << seedingName(kAllSeedings[k]) << std::right
                  << std::setprecision(2) << std::setw(9) << pct(s.seed1Titles, s.trials)
                  << std::setw(9) << pct(s.topQuarterTitles, s.trials) << std::setw(9)
                  << pct(s.top2Finals, s.trials) << std::setw(10) << s.sumChampSeed / static_cast<double>(s.trials)
                  << std::setprecision(3) << std::setw(9) << s.sumCorr / static_cast<double>(s.trials)
                  << std::setw(9) << s.sumSched / static_cast<double>(s.trials) << std::setprecision(2)
                  << std::setw(9) << 100.0 * s.sumImbalance / static_cast<double>(s.trials) << std::setw(9)
                  << pct(s.leftTitles, s.trials) << "\n";
    }
    std::cout << "\nTitle probability (%) by seed:\n";
    const int shown = std::min(n, 8);
    std::cout << std::left << std::setw(12) << "Seeding" << std::right;
    for (int s = 1; s <= shown; ++s) std::cout << std::setw(8) << ("#" + std::to_string(s));
    std::cout << "\n" << std::string(12 + 8 * shown, '-') << "\n";
    for (std::size_t k = 0; k < kAllSeedings.size(); ++k) {
        std::cout << std::left << std::setw(12) << seedingName(kAllSeedings[k]) << std::right;
        for (int s = 1; s <= shown; ++s)
            std::cout << std::setw(8) << std::setprecision(2) << pct(stats[k].titlesBySeed[s], stats[k].trials);
        std::cout << "\n";
    }
    std::cout << "\nLegend: Seed1% = top seed wins title; TopQ% = champion is in the top quarter of seeds;\n"
                 "S1&S2% = seeds 1 and 2 meet in the final; MeanChamp = average seed of champion (lower is\n"
                 "better); MeritR = Pearson correlation of seed strength with rounds advanced; Sched = share of\n"
                 "seed pairs with monotone first-round difficulty; HalfImb% = seed-sum gap between bracket\n"
                 "halves; LeftT% = titles won from the left half of the bracket.\n";
}

// ----------------------------------------------------------------------------
//  Command line and menu
// ----------------------------------------------------------------------------
static void showLayouts() {
    std::cout << "\nSeeding orders for 8 slots (leaf order, left to right):\n";
    RNG rng(1);
    for (Seeding s : kAllSeedings) {
        std::vector<int> o = makeSeedOrder(s, 8, rng);
        std::cout << "  " << std::left << std::setw(12) << seedingName(s) << std::right;
        for (int x : o) std::cout << std::setw(3) << x;
        std::cout << "\n";
    }
}

static void usage() {
    std::cout << "Usage:\n"
                 "  spelling_bee                                   interactive menu\n"
                 "  spelling_bee play [n] [seeding] [rngSeed]      play one tournament\n"
                 "  spelling_bee analyze [n] [trials] [rngSeed]    fairness study\n"
                 "  spelling_bee layouts                           show seeding orders\n"
                 "Seeding: sequential | random | standard | segregated\n";
}

static void menu() {
    while (true) {
        std::cout << "\n==== SPELLING BEE CHAMPIONSHIP ====\n"
                     "1) Play a tournament\n"
                     "2) Run fairness analysis\n"
                     "3) Show seeding orders\n"
                     "0) Exit\n"
                     "Choice: ";
        int c;
        if (!(std::cin >> c) || c == 0) return;
        if (c == 1) {
            int n;
            std::string s;
            std::uint64_t seed = std::random_device{}();
            std::cout << "Number of contestants (2-256): ";
            std::cin >> n;
            std::cout << "Seeding (sequential/random/standard/segregated): ";
            std::cin >> s;
            Seeding sd;
            if (n < 2 || n > 256 || !parseSeeding(s, sd)) {
                std::cout << "Invalid input.\n";
                continue;
            }
            playTournament(n, sd, seed);
        } else if (c == 2) {
            int n, t;
            std::cout << "Number of contestants (2-256): ";
            std::cin >> n;
            std::cout << "Number of simulated tournaments: ";
            std::cin >> t;
            if (n < 2 || n > 256 || t < 1) {
                std::cout << "Invalid input.\n";
                continue;
            }
            runAnalysis(n, t, 2026);
        } else if (c == 3) {
            showLayouts();
        }
    }
}

int main(int argc, char** argv) {
    try {
        if (argc < 2) {
            menu();
            return 0;
        }
        const std::string cmd = argv[1];
        if (cmd == "play") {
            int n = argc > 2 ? std::atoi(argv[2]) : 16;
            Seeding sd = Seeding::Standard;
            if (argc > 3 && !parseSeeding(argv[3], sd)) {
                usage();
                return 1;
            }
            std::uint64_t seed = argc > 4 ? std::strtoull(argv[4], nullptr, 10) : std::random_device{}();
            if (n < 2 || n > 256) {
                usage();
                return 1;
            }
            playTournament(n, sd, seed);
        } else if (cmd == "analyze") {
            int n = argc > 2 ? std::atoi(argv[2]) : 32;
            int t = argc > 3 ? std::atoi(argv[3]) : 20000;
            std::uint64_t seed = argc > 4 ? std::strtoull(argv[4], nullptr, 10) : 2026;
            if (n < 2 || n > 256 || t < 1) {
                usage();
                return 1;
            }
            runAnalysis(n, t, seed);
        } else if (cmd == "layouts") {
            showLayouts();
        } else {
            usage();
            return 1;
        }
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 2;
    }
    return 0;
}
