#pragma once
#include <string>
#include <vector>
#include <array>
#include <cmath>
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <stdexcept>

// ==============================================================================
// FormulaParser
//
// High-speed AST-compiled mathematical expression evaluator for wavetable synthesis.
// Supports both:
//   1) Native / DUNE3-style formulas: x in [0, 1), t in [0, 2*pi), y in [0, 1]
//   2) Xfer Serum formulas:
//        x in [-1, 1], w in [0, 1), z in [0, 1], y in [-1, 1] (or [0, 1]),
//        q in [1..512] (FFT spectral harmonic mode), n in [1..256] (frame number),
//        in / sel / v (current waveform sample), rand (static random), rrnd (frame random),
//        rint(), int(), ln(), log(), log10(), sum(...), avg(...), min(...), max(...),
//        sinc(), cheb(), fold(), wrap(), saw(), tri(), sqr(), pulse(),
//        modulo %, logical !, &&, ||, &, |, ternary ? :, and implicit multiplication.
// ==============================================================================
class FormulaParser
{
public:
    FormulaParser() = default;

    void setSerumMode(bool enabled) noexcept { serumMode = enabled; }
    bool isSerumMode() const noexcept { return serumMode; }
    bool isAutoDetectedSerum() const noexcept { return autoDetectedSerum; }
    bool usesSpectralQ() const noexcept { return hasVarQ; }
    bool usesBipolarY() const noexcept { return hasVarZ || hasNegativeYCheck; }

    bool setFormula(const std::string& rawFormulaStr)
    {
        compileError.clear();
        nodes.clear();
        rootNode = -1;
        hasVarQ = false;
        hasVarZ = false;
        hasVarW = false;
        hasVarY = false;
        hasVarN = false;
        hasNegativeYCheck = false;
        autoDetectedSerum = false;

        formula = preprocessFormula(rawFormulaStr, autoDetectedSerum, hasNegativeYCheck);
        if (formula.empty())
        {
            compileError = "Formula is empty";
            return false;
        }

        pos = 0;
        try
        {
            rootNode = compileExpression();
            if (pos < formula.length())
            {
                compileError = "Syntax error: Extra characters at end: " + formula.substr(pos);
                rootNode = -1;
                return false;
            }
        }
        catch (const std::exception& e)
        {
            compileError = e.what();
            rootNode = -1;
            return false;
        }
        catch (...)
        {
            compileError = "Syntax error or undefined function.";
            rootNode = -1;
            return false;
        }

        if (hasVarQ || hasVarZ || hasVarW || hasVarN)
            autoDetectedSerum = true;

        return rootNode >= 0;
    }

    bool validate(std::string& outErrorMessage) const
    {
        if (rootNode < 0 || !compileError.empty())
        {
            outErrorMessage = compileError.empty() ? "Invalid formula." : compileError;
            return false;
        }
        return true;
    }

    // Standard evaluation entry point:
    //   xNorm01 in [0, 1), yNorm01 in [0, 1]
    //   Automatically maps x/y/z/w/t according to active mode (Native vs Serum).
    double evaluate(double xNorm01, double yNorm01) const noexcept
    {
        return evaluate(xNorm01, yNorm01, 0.0, 0);
    }

    double evaluate(double xNorm01, double yNorm01, double vVal, int frameIdx = 0) const noexcept
    {
        if (rootNode < 0) return 0.0;

        EvalContext ctx;
        ctx.w = xNorm01;
        ctx.t = xNorm01 * kTwoPi;
        ctx.z = yNorm01;
        ctx.v = vVal;
        ctx.n = static_cast<double>(frameIdx + 1);
        ctx.q = 1.0;
        ctx.frameIdx = frameIdx;

        const bool useSerum = serumMode || autoDetectedSerum;
        ctx.useSerumLog = useSerum;
        if (useSerum)
        {
            ctx.x = 2.0 * xNorm01 - 1.0;
            ctx.y = usesBipolarY() ? (2.0 * yNorm01 - 1.0) : yNorm01;
        }
        else
        {
            ctx.x = xNorm01;
            ctx.y = yNorm01;
        }

        const double res = evalNode(rootNode, ctx);
        return (std::isnan(res) || !std::isfinite(res)) ? 0.0 : res;
    }

    // Spectral FFT evaluation entry point (when usesSpectralQ() == true):
    //   qBin in [1 .. 512], zNorm01 in [0, 1]
    double evaluateSpectral(int qBin, double zNorm01, int frameIdx = 0, double inVal = 0.0) const noexcept
    {
        if (rootNode < 0) return 0.0;

        EvalContext ctx;
        ctx.q = static_cast<double>(qBin);
        ctx.w = static_cast<double>(qBin - 1) / 512.0;
        ctx.x = 2.0 * ctx.w - 1.0;
        ctx.t = ctx.w * kTwoPi;
        ctx.z = zNorm01;
        ctx.y = usesBipolarY() ? (2.0 * zNorm01 - 1.0) : zNorm01;
        ctx.n = static_cast<double>(frameIdx + 1);
        ctx.v = inVal;
        ctx.frameIdx = frameIdx;
        ctx.useSerumLog = true;

        const double res = evalNode(rootNode, ctx);
        return (std::isnan(res) || !std::isfinite(res)) ? 0.0 : res;
    }

private:
    static constexpr double kPi    = 3.14159265358979323846;
    static constexpr double kTwoPi = 6.28318530717958647692;
    static constexpr double kE     = 2.71828182845904523536;

    enum class NodeType : uint8_t
    {
        Literal,
        VarX, VarY, VarZ, VarW, VarT, VarQ, VarN, VarV, VarRand, VarRrnd,
        UnaryNeg, UnaryNot,
        Add, Sub, Mul, Div, Mod, Pow,
        Lt, Gt, Le, Ge, Eq, Ne,
        LogicAnd, LogicOr,
        Ternary,
        // 1-arg functions
        FnSin, FnCos, FnTan,
        FnAsin, FnAcos, FnAtan,
        FnSinh, FnCosh, FnTanh,
        FnAsinh, FnAcosh, FnAtanh,
        FnAbs, FnSqrt, FnCbrt,
        FnExp, FnExp2, FnLn, FnLog, FnLog2, FnLog10,
        FnSgn, FnRint, FnInt, FnFloor, FnCeil, FnRound, FnTrunc, FnFrac,
        FnSinc, FnFold, FnWrap, FnSaw, FnTri, FnSqr,
        FnRnd, FnRrnd, FnNoise1D,
        // 2-arg functions
        FnAtan2, FnPow, FnMod, FnFmod, FnStep, FnHypot, FnCheb, FnPulse, FnNoise2D,
        // 3-arg functions
        FnClamp, FnLerp, FnSmoothstep,
        // Variadic functions (1..N args)
        FnMin, FnMax, FnSum, FnAvg
    };

    struct Node
    {
        NodeType type = NodeType::Literal;
        double literal = 0.0;
        int a = -1;
        int b = -1;
        int c = -1;
        uint16_t varArgStart = 0;
        uint16_t varArgCount = 0;
    };

    struct EvalContext
    {
        double x = 0.0;
        double y = 0.0;
        double z = 0.0;
        double w = 0.0;
        double t = 0.0;
        double q = 1.0;
        double n = 1.0;
        double v = 0.0;
        int frameIdx = 0;
        bool useSerumLog = false;
    };

    std::string formula;
    std::string compileError;
    size_t pos = 0;
    std::vector<Node> nodes;
    std::vector<int> varArgPool;
    int rootNode = -1;

    bool serumMode = false;
    bool autoDetectedSerum = false;
    bool hasVarQ = false;
    bool hasVarZ = false;
    bool hasVarW = false;
    bool hasVarY = false;
    bool hasVarN = false;
    bool hasNegativeYCheck = false;

    static inline double safeVal(double val) noexcept
    {
        return (std::isnan(val) || !std::isfinite(val)) ? 0.0 : val;
    }

    static inline double hashIntToBipolar(int64_t n) noexcept
    {
        uint64_t h = static_cast<uint64_t>(n) * 0x9E3779B97F4A7C15ULL;
        h = (h ^ (h >> 30)) * 0xBF58476D1CE4E5B9ULL;
        h = (h ^ (h >> 27)) * 0x94D049BB133111EBULL;
        h = h ^ (h >> 31);
        return (static_cast<double>(h & 0x1FFFFFFFFFFFFFULL) / static_cast<double>(0x1FFFFFFFFFFFFFULL)) * 2.0 - 1.0;
    }

    static inline double evalValueNoise1D(double z) noexcept
    {
        if (!std::isfinite(z)) return 0.0;
        const double fl = std::floor(z);
        const int64_t i0 = static_cast<int64_t>(fl);
        const double f = z - fl;
        const double u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
        const double v0 = hashIntToBipolar(i0);
        const double v1 = hashIntToBipolar(i0 + 1);
        return v0 + (v1 - v0) * u;
    }

    static inline double evalValueNoise2D(double x, double y) noexcept
    {
        if (!std::isfinite(x) || !std::isfinite(y)) return 0.0;
        const double fx = std::floor(x), fy = std::floor(y);
        const int64_t ix = static_cast<int64_t>(fx), iy = static_cast<int64_t>(fy);
        const double dx = x - fx, dy = y - fy;
        const double ux = dx * dx * (3.0 - 2.0 * dx);
        const double uy = dy * dy * (3.0 - 2.0 * dy);
        auto h2 = [](int64_t a, int64_t b) noexcept {
            return hashIntToBipolar(a * 73856093LL ^ b * 19349663LL);
        };
        const double v00 = h2(ix, iy),     v10 = h2(ix + 1, iy);
        const double v01 = h2(ix, iy + 1), v11 = h2(ix + 1, iy + 1);
        const double a = v00 + (v10 - v00) * ux;
        const double b = v01 + (v11 - v01) * ux;
        return a + (b - a) * uy;
    }

    static inline double foldWave(double v) noexcept
    {
        if (!std::isfinite(v)) return 0.0;
        double p = (v + 1.0) * 0.25;
        p -= std::floor(p);
        return 1.0 - 4.0 * std::abs(p - 0.5);
    }

    static inline double wrapWave(double v) noexcept
    {
        if (!std::isfinite(v)) return 0.0;
        double p = (v + 1.0) * 0.5;
        p -= std::floor(p);
        return 2.0 * p - 1.0;
    }

    // Strip comments, extract Serum [formula][name] format, strip spaces, lowercase, and insert implicit '*'
    static std::string preprocessFormula(const std::string& raw, bool& outAutoSerum, bool& outNegY)
    {
        outAutoSerum = false;
        outNegY = false;

        // 1. Strip // line comments and /* */ block comments
        std::string noComments;
        noComments.reserve(raw.size());
        for (size_t i = 0; i < raw.size(); ++i)
        {
            if (i + 1 < raw.size() && raw[i] == '/' && raw[i + 1] == '/')
            {
                while (i < raw.size() && raw[i] != '\n' && raw[i] != '\r') ++i;
                continue;
            }
            if (i + 1 < raw.size() && raw[i] == '/' && raw[i + 1] == '*')
            {
                i += 2;
                while (i + 1 < raw.size() && !(raw[i] == '*' && raw[i + 1] == '/')) ++i;
                ++i;
                continue;
            }
            noComments += raw[i];
        }

        // 2. Remove whitespace and lowercase
        std::string compact;
        compact.reserve(noComments.size());
        for (char c : noComments)
        {
            if (!std::isspace(static_cast<unsigned char>(c)))
                compact += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }

        // 3. Support Serum Formulae.txt bracket format: [formula][preset name]([n])
        if (!compact.empty() && compact.front() == '[')
        {
            const size_t closePos = compact.find(']');
            if (closePos != std::string::npos && closePos > 1)
            {
                compact = compact.substr(1, closePos - 1);
                outAutoSerum = true;
            }
        }

        if (compact.empty()) return {};

        // 4. Detect Serum-style markers in expression text
        if (compact.find("y<0") != std::string::npos || compact.find("-y*") != std::string::npos)
            outNegY = true;

        const bool hasNativeTwoPi = (compact.find("6.283185") != std::string::npos
                                  || compact.find("2*pi") != std::string::npos
                                  || compact.find("pi*2") != std::string::npos
                                  || compact.find("tau") != std::string::npos);
        if (!hasNativeTwoPi && (compact.find("x*pi") != std::string::npos || compact.find("pi*x") != std::string::npos))
            outAutoSerum = true;

        // 5. Insert implicit multiplication:
        //    - number followed by letter or '(' (except scientific notation e/E)
        //    - ')' followed by '(', digit, '.', or letter
        std::string out;
        out.reserve(compact.size() + 16);
        bool inNumber = false;
        for (size_t i = 0; i < compact.size(); ++i)
        {
            const char c = compact[i];
            const bool prevIsIdentChar = (i > 0 && (std::isalpha(static_cast<unsigned char>(compact[i - 1])) || compact[i - 1] == '_'));
            if (std::isdigit(static_cast<unsigned char>(c)) || c == '.')
            {
                if (!prevIsIdentChar) inNumber = true;
            }
            else if ((c == 'e') && inNumber && i + 1 < compact.size()
                     && (std::isdigit(static_cast<unsigned char>(compact[i + 1])) || compact[i + 1] == '+' || compact[i + 1] == '-'))
            {
                // scientific notation exponent: keep inNumber
            }
            else if (!std::isdigit(static_cast<unsigned char>(c)))
            {
                inNumber = false;
            }

            out += c;

            if (i + 1 < compact.size())
            {
                const char next = compact[i + 1];
                if (c == ')')
                {
                    if (next == '(' || std::isdigit(static_cast<unsigned char>(next))
                        || next == '.' || std::isalpha(static_cast<unsigned char>(next)) || next == '_')
                    {
                        out += '*';
                    }
                }
                else if (inNumber && (std::isdigit(static_cast<unsigned char>(c)) || c == '.'))
                {
                    const bool isSci = (next == 'e' && i + 2 < compact.size()
                                        && (std::isdigit(static_cast<unsigned char>(compact[i + 2]))
                                            || compact[i + 2] == '+' || compact[i + 2] == '-'));
                    if (!isSci && (next == '(' || std::isalpha(static_cast<unsigned char>(next)) || next == '_'))
                    {
                        out += '*';
                        inNumber = false;
                    }
                }
            }
        }
        return out;
    }

    int addNode(const Node& n)
    {
        nodes.push_back(n);
        return static_cast<int>(nodes.size()) - 1;
    }

    char peek() const noexcept
    {
        return (pos < formula.length()) ? formula[pos] : '\0';
    }

    char peekAhead(size_t offset = 0) const noexcept
    {
        return (pos + offset < formula.length()) ? formula[pos + offset] : '\0';
    }

    char get() noexcept
    {
        return (pos < formula.length()) ? formula[pos++] : '\0';
    }

    void consume(char expected)
    {
        if (get() != expected)
            throw std::runtime_error(std::string("Expected '") + expected + "'");
    }

    int compileExpression()
    {
        return compileTernary();
    }

    int compileTernary()
    {
        int cond = compileLogicalOr();
        if (peek() == '?')
        {
            consume('?');
            int trueIdx = compileTernary();
            consume(':');
            int falseIdx = compileTernary();
            Node n;
            n.type = NodeType::Ternary;
            n.a = cond;
            n.b = trueIdx;
            n.c = falseIdx;
            return addNode(n);
        }
        return cond;
    }

    int compileLogicalOr()
    {
        int left = compileLogicalAnd();
        while (peek() == '|')
        {
            consume('|');
            if (peek() == '|') consume('|');
            int right = compileLogicalAnd();
            Node n;
            n.type = NodeType::LogicOr;
            n.a = left;
            n.b = right;
            left = addNode(n);
        }
        return left;
    }

    int compileLogicalAnd()
    {
        int left = compileEquality();
        while (peek() == '&')
        {
            consume('&');
            if (peek() == '&') consume('&');
            int right = compileEquality();
            Node n;
            n.type = NodeType::LogicAnd;
            n.a = left;
            n.b = right;
            left = addNode(n);
        }
        return left;
    }

    int compileEquality()
    {
        int left = compileRelational();
        while (true)
        {
            if (peek() == '=' && peekAhead(1) == '=')
            {
                consume('='); consume('=');
                int right = compileRelational();
                Node n; n.type = NodeType::Eq; n.a = left; n.b = right;
                left = addNode(n);
            }
            else if (peek() == '!' && peekAhead(1) == '=')
            {
                consume('!'); consume('=');
                int right = compileRelational();
                Node n; n.type = NodeType::Ne; n.a = left; n.b = right;
                left = addNode(n);
            }
            else break;
        }
        return left;
    }

    int compileRelational()
    {
        int left = compileAdditive();
        while (true)
        {
            if (peek() == '<' && peekAhead(1) == '=')
            {
                consume('<'); consume('=');
                int right = compileAdditive();
                Node n; n.type = NodeType::Le; n.a = left; n.b = right;
                left = addNode(n);
            }
            else if (peek() == '>' && peekAhead(1) == '=')
            {
                consume('>'); consume('=');
                int right = compileAdditive();
                Node n; n.type = NodeType::Ge; n.a = left; n.b = right;
                left = addNode(n);
            }
            else if (peek() == '<')
            {
                consume('<');
                int right = compileAdditive();
                Node n; n.type = NodeType::Lt; n.a = left; n.b = right;
                left = addNode(n);
            }
            else if (peek() == '>')
            {
                consume('>');
                int right = compileAdditive();
                Node n; n.type = NodeType::Gt; n.a = left; n.b = right;
                left = addNode(n);
            }
            else break;
        }
        return left;
    }

    int compileAdditive()
    {
        int left = compileTerm();
        while (true)
        {
            const char c = peek();
            if (c == '+')
            {
                consume('+');
                int right = compileTerm();
                Node n; n.type = NodeType::Add; n.a = left; n.b = right;
                left = addNode(n);
            }
            else if (c == '-')
            {
                consume('-');
                int right = compileTerm();
                Node n; n.type = NodeType::Sub; n.a = left; n.b = right;
                left = addNode(n);
            }
            else break;
        }
        return left;
    }

    int compileTerm()
    {
        int left = compileFactor();
        while (true)
        {
            const char c = peek();
            if (c == '*')
            {
                consume('*');
                int right = compileFactor();
                Node n; n.type = NodeType::Mul; n.a = left; n.b = right;
                left = addNode(n);
            }
            else if (c == '/')
            {
                consume('/');
                int right = compileFactor();
                Node n; n.type = NodeType::Div; n.a = left; n.b = right;
                left = addNode(n);
            }
            else if (c == '%')
            {
                consume('%');
                int right = compileFactor();
                Node n; n.type = NodeType::Mod; n.a = left; n.b = right;
                left = addNode(n);
            }
            else break;
        }
        return left;
    }

    int compileFactor()
    {
        if (peek() == '+')
        {
            consume('+');
            return compileFactor();
        }
        if (peek() == '-')
        {
            consume('-');
            int operand = compileFactor();
            Node n; n.type = NodeType::UnaryNeg; n.a = operand;
            return addNode(n);
        }
        if (peek() == '!' && peekAhead(1) != '=')
        {
            consume('!');
            int operand = compileFactor();
            Node n; n.type = NodeType::UnaryNot; n.a = operand;
            return addNode(n);
        }

        int base = compilePrimary();
        if (peek() == '^')
        {
            consume('^');
            int expIdx = compileFactor();
            Node n; n.type = NodeType::Pow; n.a = base; n.b = expIdx;
            return addNode(n);
        }
        return base;
    }

    int compilePrimary()
    {
        const char c = peek();

        if (c == '(')
        {
            consume('(');
            int inner = compileExpression();
            consume(')');
            return inner;
        }

        if (std::isdigit(static_cast<unsigned char>(c)) || c == '.')
        {
            std::string numStr;
            int dotCount = 0;
            int digitCount = 0;
            while (std::isdigit(static_cast<unsigned char>(peek())) || peek() == '.')
            {
                const char ch = get();
                if (ch == '.')
                {
                    if (++dotCount > 1)
                        throw std::runtime_error("Invalid number literal: multiple decimal points");
                }
                else
                {
                    ++digitCount;
                }
                numStr += ch;
            }
            if (digitCount == 0)
                throw std::runtime_error("Invalid number literal");

            if (peek() == 'e' || peek() == 'E')
            {
                numStr += get();
                if (peek() == '+' || peek() == '-') numStr += get();
                int expDigits = 0;
                while (std::isdigit(static_cast<unsigned char>(peek())))
                {
                    numStr += get();
                    ++expDigits;
                }
                if (expDigits == 0)
                    throw std::runtime_error("Invalid scientific notation in number literal");
            }

            size_t parsedLen = 0;
            double val = 0.0;
            try
            {
                val = std::stod(numStr, &parsedLen);
            }
            catch (...)
            {
                throw std::runtime_error("Invalid number literal: " + numStr);
            }
            if (parsedLen != numStr.size())
                throw std::runtime_error("Invalid number literal: " + numStr);

            Node n;
            n.type = NodeType::Literal;
            n.literal = safeVal(val);
            return addNode(n);
        }

        if (std::isalpha(static_cast<unsigned char>(c)) || c == '_')
        {
            std::string name;
            while (std::isalpha(static_cast<unsigned char>(peek()))
                   || peek() == '_'
                   || std::isdigit(static_cast<unsigned char>(peek())))
            {
                name += get();
            }

            // Function call if followed by '('
            if (peek() == '(')
            {
                consume('(');
                std::vector<int> args;
                if (peek() != ')')
                {
                    args.push_back(compileExpression());
                    while (peek() == ',')
                    {
                        consume(',');
                        args.push_back(compileExpression());
                    }
                }
                consume(')');
                return compileFunctionCall(name, args);
            }

            // Variable or Constant
            Node n;
            if (name == "x") { n.type = NodeType::VarX; return addNode(n); }
            if (name == "y") { hasVarY = true; n.type = NodeType::VarY; return addNode(n); }
            if (name == "z") { hasVarZ = true; n.type = NodeType::VarZ; return addNode(n); }
            if (name == "w") { hasVarW = true; n.type = NodeType::VarW; return addNode(n); }
            if (name == "t") { n.type = NodeType::VarT; return addNode(n); }
            if (name == "q") { hasVarQ = true; n.type = NodeType::VarQ; return addNode(n); }
            if (name == "n") { hasVarN = true; n.type = NodeType::VarN; return addNode(n); }
            if (name == "v" || name == "in" || name == "sel") { n.type = NodeType::VarV; return addNode(n); }
            if (name == "rand") { autoDetectedSerum = true; n.type = NodeType::VarRand; return addNode(n); }
            if (name == "rrnd") { autoDetectedSerum = true; n.type = NodeType::VarRrnd; return addNode(n); }
            if (name == "pi")  { n.type = NodeType::Literal; n.literal = kPi; return addNode(n); }
            if (name == "e")   { n.type = NodeType::Literal; n.literal = kE; return addNode(n); }
            if (name == "tau") { n.type = NodeType::Literal; n.literal = kTwoPi; return addNode(n); }

            throw std::runtime_error("Unknown variable: " + name);
        }

        throw std::runtime_error(std::string("Unexpected token: ") + (c != '\0' ? std::string(1, c) : "end of formula"));
    }

    int compileFunctionCall(const std::string& name, const std::vector<int>& args)
    {
        auto requireArgs = [&](size_t expected) {
            if (args.size() != expected)
                throw std::runtime_error("Function '" + name + "' requires " + std::to_string(expected) + " argument(s)");
        };
        auto requireMinArgs = [&](size_t minExpected) {
            if (args.size() < minExpected)
                throw std::runtime_error("Function '" + name + "' requires at least " + std::to_string(minExpected) + " argument(s)");
        };

        auto make1 = [&](NodeType t) {
            requireArgs(1);
            Node n; n.type = t; n.a = args[0];
            return addNode(n);
        };
        auto make2 = [&](NodeType t) {
            requireArgs(2);
            Node n; n.type = t; n.a = args[0]; n.b = args[1];
            return addNode(n);
        };
        auto make3 = [&](NodeType t) {
            requireArgs(3);
            Node n; n.type = t; n.a = args[0]; n.b = args[1]; n.c = args[2];
            return addNode(n);
        };
        auto makeVariadic = [&](NodeType t, size_t minCount) {
            requireMinArgs(minCount);
            Node n;
            n.type = t;
            n.varArgStart = static_cast<uint16_t>(varArgPool.size());
            n.varArgCount = static_cast<uint16_t>(args.size());
            for (int idx : args) varArgPool.push_back(idx);
            return addNode(n);
        };

        // 1-arg standard functions
        if (name == "sin")   return make1(NodeType::FnSin);
        if (name == "cos")   return make1(NodeType::FnCos);
        if (name == "tan")   return make1(NodeType::FnTan);
        if (name == "sinh")  return make1(NodeType::FnSinh);
        if (name == "cosh")  return make1(NodeType::FnCosh);
        if (name == "tanh")  return make1(NodeType::FnTanh);
        if (name == "asin")  return make1(NodeType::FnAsin);
        if (name == "acos")  return make1(NodeType::FnAcos);
        if (name == "atan")  return make1(NodeType::FnAtan);
        if (name == "asinh") return make1(NodeType::FnAsinh);
        if (name == "acosh") return make1(NodeType::FnAcosh);
        if (name == "atanh") return make1(NodeType::FnAtanh);
        if (name == "abs")   return make1(NodeType::FnAbs);
        if (name == "sqrt")  return make1(NodeType::FnSqrt);
        if (name == "cbrt")  return make1(NodeType::FnCbrt);
        if (name == "exp")   return make1(NodeType::FnExp);
        if (name == "exp2")  return make1(NodeType::FnExp2);
        if (name == "ln")    { autoDetectedSerum = true; return make1(NodeType::FnLn); }
        if (name == "log")   return make1(NodeType::FnLog);
        if (name == "log2")  return make1(NodeType::FnLog2);
        if (name == "log10") return make1(NodeType::FnLog10);
        if (name == "sgn" || name == "sign") return make1(NodeType::FnSgn);
        if (name == "rint")  { autoDetectedSerum = true; return make1(NodeType::FnRint); }
        if (name == "int")   { autoDetectedSerum = true; return make1(NodeType::FnInt); }
        if (name == "floor") return make1(NodeType::FnFloor);
        if (name == "ceil")  return make1(NodeType::FnCeil);
        if (name == "round") return make1(NodeType::FnRound);
        if (name == "trunc") return make1(NodeType::FnTrunc);
        if (name == "frac")  return make1(NodeType::FnFrac);

        // Modern waveform helper functions
        if (name == "sinc")  return make1(NodeType::FnSinc);
        if (name == "fold")  return make1(NodeType::FnFold);
        if (name == "wrap")  return make1(NodeType::FnWrap);
        if (name == "saw")   return make1(NodeType::FnSaw);
        if (name == "tri")   return make1(NodeType::FnTri);
        if (name == "sqr" || name == "square") return make1(NodeType::FnSqr);

        // Random & Noise (0, 1, or 2 args)
        if (name == "rnd" || name == "rand")
        {
            if (args.empty())
            {
                Node n; n.type = NodeType::VarRand;
                return addNode(n);
            }
            return make1(NodeType::FnRnd);
        }
        if (name == "rrnd")
        {
            autoDetectedSerum = true;
            if (args.empty())
            {
                Node n; n.type = NodeType::VarRrnd;
                return addNode(n);
            }
            return make1(NodeType::FnRrnd);
        }
        if (name == "noise")
        {
            if (args.size() == 2) return make2(NodeType::FnNoise2D);
            return make1(NodeType::FnNoise1D);
        }

        // 2-arg functions
        if (name == "atan2") return make2(NodeType::FnAtan2);
        if (name == "pow")   return make2(NodeType::FnPow);
        if (name == "mod")   return make2(NodeType::FnMod);
        if (name == "fmod")  return make2(NodeType::FnFmod);
        if (name == "step")  return make2(NodeType::FnStep);
        if (name == "hypot") return make2(NodeType::FnHypot);
        if (name == "cheb")  return make2(NodeType::FnCheb);
        if (name == "pulse") return make2(NodeType::FnPulse);

        // 3-arg functions (and 1-arg clip)
        if (name == "clamp") return make3(NodeType::FnClamp);
        if (name == "clip")
        {
            if (args.size() == 1)
            {
                Node lo; lo.type = NodeType::Literal; lo.literal = -1.0; int loIdx = addNode(lo);
                Node hi; hi.type = NodeType::Literal; hi.literal =  1.0; int hiIdx = addNode(hi);
                Node n; n.type = NodeType::FnClamp; n.a = args[0]; n.b = loIdx; n.c = hiIdx;
                return addNode(n);
            }
            return make3(NodeType::FnClamp);
        }
        if (name == "lerp")       return make3(NodeType::FnLerp);
        if (name == "smoothstep") return make3(NodeType::FnSmoothstep);
        if (name == "if" || name == "sel")
        {
            requireArgs(3);
            Node n; n.type = NodeType::Ternary; n.a = args[0]; n.b = args[1]; n.c = args[2];
            return addNode(n);
        }

        // Variadic aggregation functions (muParser / Serum compatible: 1 or more args)
        if (name == "min") return makeVariadic(NodeType::FnMin, 1);
        if (name == "max") return makeVariadic(NodeType::FnMax, 1);
        if (name == "sum") { autoDetectedSerum = true; return makeVariadic(NodeType::FnSum, 1); }
        if (name == "avg") { autoDetectedSerum = true; return makeVariadic(NodeType::FnAvg, 1); }

        throw std::runtime_error("Unknown function: " + name);
    }

    double evalNode(int idx, const EvalContext& ctx) const noexcept
    {
        if (idx < 0 || idx >= static_cast<int>(nodes.size())) return 0.0;
        const Node& n = nodes[static_cast<size_t>(idx)];

        switch (n.type)
        {
            case NodeType::Literal: return n.literal;
            case NodeType::VarX:    return ctx.x;
            case NodeType::VarY:    return ctx.y;
            case NodeType::VarZ:    return ctx.z;
            case NodeType::VarW:    return ctx.w;
            case NodeType::VarT:    return ctx.t;
            case NodeType::VarQ:    return ctx.q;
            case NodeType::VarN:    return ctx.n;
            case NodeType::VarV:    return ctx.v;
            case NodeType::VarRand:
            {
                const int64_t seed = static_cast<int64_t>(std::llround(ctx.w * 4096.0)) + static_cast<int64_t>(ctx.q) * 131LL;
                return hashIntToBipolar(seed);
            }
            case NodeType::VarRrnd:
            {
                const int64_t seed = static_cast<int64_t>(std::llround(ctx.w * 4096.0))
                                   + static_cast<int64_t>(ctx.q) * 131LL
                                   + static_cast<int64_t>(ctx.frameIdx + 1) * 100003LL;
                return hashIntToBipolar(seed);
            }

            case NodeType::UnaryNeg: return -evalNode(n.a, ctx);
            case NodeType::UnaryNot: return (std::abs(evalNode(n.a, ctx)) <= 1e-9) ? 1.0 : 0.0;

            case NodeType::Add: return safeVal(evalNode(n.a, ctx) + evalNode(n.b, ctx));
            case NodeType::Sub: return safeVal(evalNode(n.a, ctx) - evalNode(n.b, ctx));
            case NodeType::Mul: return safeVal(evalNode(n.a, ctx) * evalNode(n.b, ctx));
            case NodeType::Div:
            {
                const double denom = evalNode(n.b, ctx);
                return (std::abs(denom) < 1e-15 || !std::isfinite(denom)) ? 0.0 : safeVal(evalNode(n.a, ctx) / denom);
            }
            case NodeType::Mod:
            {
                const double denom = evalNode(n.b, ctx);
                return (std::abs(denom) < 1e-15 || !std::isfinite(denom)) ? 0.0 : safeVal(std::fmod(evalNode(n.a, ctx), denom));
            }
            case NodeType::Pow:
            {
                const double base = evalNode(n.a, ctx);
                const double expVal = evalNode(n.b, ctx);
                if (base < 0.0 && std::floor(expVal) != expVal) return 0.0;
                return safeVal(std::pow(base, expVal));
            }

            case NodeType::Lt: return (evalNode(n.a, ctx) <  evalNode(n.b, ctx)) ? 1.0 : 0.0;
            case NodeType::Gt: return (evalNode(n.a, ctx) >  evalNode(n.b, ctx)) ? 1.0 : 0.0;
            case NodeType::Le: return (evalNode(n.a, ctx) <= evalNode(n.b, ctx) + 1e-7) ? 1.0 : 0.0;
            case NodeType::Ge: return (evalNode(n.a, ctx) >= evalNode(n.b, ctx) - 1e-7) ? 1.0 : 0.0;
            case NodeType::Eq: return (std::abs(evalNode(n.a, ctx) - evalNode(n.b, ctx)) < 1e-7) ? 1.0 : 0.0;
            case NodeType::Ne: return (std::abs(evalNode(n.a, ctx) - evalNode(n.b, ctx)) >= 1e-7) ? 1.0 : 0.0;

            case NodeType::LogicAnd:
                return (std::abs(evalNode(n.a, ctx)) > 1e-9 && std::abs(evalNode(n.b, ctx)) > 1e-9) ? 1.0 : 0.0;
            case NodeType::LogicOr:
                return (std::abs(evalNode(n.a, ctx)) > 1e-9 || std::abs(evalNode(n.b, ctx)) > 1e-9) ? 1.0 : 0.0;

            case NodeType::Ternary:
                return (std::abs(evalNode(n.a, ctx)) > 1e-9) ? evalNode(n.b, ctx) : evalNode(n.c, ctx);

            case NodeType::FnSin:   return safeVal(std::sin(evalNode(n.a, ctx)));
            case NodeType::FnCos:   return safeVal(std::cos(evalNode(n.a, ctx)));
            case NodeType::FnTan:   return safeVal(std::clamp(std::tan(evalNode(n.a, ctx)), -50.0, 50.0));
            case NodeType::FnSinh:  return safeVal(std::sinh(std::clamp(evalNode(n.a, ctx), -700.0, 700.0)));
            case NodeType::FnCosh:  return safeVal(std::cosh(std::clamp(evalNode(n.a, ctx), -700.0, 700.0)));
            case NodeType::FnTanh:  return safeVal(std::tanh(evalNode(n.a, ctx)));
            case NodeType::FnAsin:  return safeVal(std::asin(std::clamp(evalNode(n.a, ctx), -1.0, 1.0)));
            case NodeType::FnAcos:  return safeVal(std::acos(std::clamp(evalNode(n.a, ctx), -1.0, 1.0)));
            case NodeType::FnAtan:  return safeVal(std::atan(evalNode(n.a, ctx)));
            case NodeType::FnAsinh: return safeVal(std::asinh(evalNode(n.a, ctx)));
            case NodeType::FnAcosh: return safeVal(std::acosh(std::max(1.0, evalNode(n.a, ctx))));
            case NodeType::FnAtanh: return safeVal(std::atanh(std::clamp(evalNode(n.a, ctx), -0.999999, 0.999999)));
            case NodeType::FnAbs:   return std::abs(evalNode(n.a, ctx));
            case NodeType::FnSqrt:  return safeVal(std::sqrt(std::max(0.0, evalNode(n.a, ctx))));
            case NodeType::FnCbrt:  return safeVal(std::cbrt(evalNode(n.a, ctx)));
            case NodeType::FnExp:   return safeVal(std::exp(std::clamp(evalNode(n.a, ctx), -700.0, 700.0)));
            case NodeType::FnExp2:  return safeVal(std::exp2(std::clamp(evalNode(n.a, ctx), -1022.0, 1023.0)));
            case NodeType::FnLn:    return safeVal(std::log(std::max(1e-300, evalNode(n.a, ctx))));
            case NodeType::FnLog:
            {
                const double a = evalNode(n.a, ctx);
                if (a <= 0.0) return 0.0;
                return safeVal(ctx.useSerumLog ? std::log10(a) : std::log(a));
            }
            case NodeType::FnLog2:  { const double a = evalNode(n.a, ctx); return (a <= 0.0) ? 0.0 : safeVal(std::log2(a)); }
            case NodeType::FnLog10: { const double a = evalNode(n.a, ctx); return (a <= 0.0) ? 0.0 : safeVal(std::log10(a)); }
            case NodeType::FnSgn:
            {
                const double a = evalNode(n.a, ctx);
                return (a > 0.0) ? 1.0 : ((a < 0.0) ? -1.0 : 0.0);
            }
            case NodeType::FnRint:  return safeVal(std::rint(evalNode(n.a, ctx)));
            case NodeType::FnInt:   return safeVal(std::trunc(evalNode(n.a, ctx)));
            case NodeType::FnFloor: return safeVal(std::floor(evalNode(n.a, ctx)));
            case NodeType::FnCeil:  return safeVal(std::ceil(evalNode(n.a, ctx)));
            case NodeType::FnRound: return safeVal(std::round(evalNode(n.a, ctx)));
            case NodeType::FnTrunc: return safeVal(std::trunc(evalNode(n.a, ctx)));
            case NodeType::FnFrac:
            {
                const double a = evalNode(n.a, ctx);
                return safeVal(a - std::floor(a));
            }
            case NodeType::FnSinc:
            {
                const double a = evalNode(n.a, ctx) * kPi;
                return (std::abs(a) < 1e-9) ? 1.0 : safeVal(std::sin(a) / a);
            }
            case NodeType::FnFold: return foldWave(evalNode(n.a, ctx));
            case NodeType::FnWrap: return wrapWave(evalNode(n.a, ctx));
            case NodeType::FnSaw:
            {
                const double p = evalNode(n.a, ctx) / kTwoPi;
                return 2.0 * (p - std::floor(p + 0.5));
            }
            case NodeType::FnTri:
                return (2.0 / kPi) * std::asin(std::sin(evalNode(n.a, ctx)));
            case NodeType::FnSqr:
                return (std::sin(evalNode(n.a, ctx)) >= 0.0) ? 1.0 : -1.0;

            case NodeType::FnRnd:
            {
                const double amp = evalNode(n.a, ctx);
                return safeVal(evalValueNoise1D(ctx.w * 256.0 + 17.3) * amp);
            }
            case NodeType::FnRrnd:
            {
                const double amp = evalNode(n.a, ctx);
                return safeVal(evalValueNoise1D(ctx.w * 256.0 + static_cast<double>(ctx.frameIdx) * 31.7) * amp);
            }
            case NodeType::FnNoise1D:
                return evalValueNoise1D(evalNode(n.a, ctx));
            case NodeType::FnNoise2D:
                return evalValueNoise2D(evalNode(n.a, ctx), evalNode(n.b, ctx));

            case NodeType::FnAtan2: return safeVal(std::atan2(evalNode(n.a, ctx), evalNode(n.b, ctx)));
            case NodeType::FnPow:
            {
                const double base = evalNode(n.a, ctx);
                const double expVal = evalNode(n.b, ctx);
                if (base < 0.0 && std::floor(expVal) != expVal) return 0.0;
                return safeVal(std::pow(base, expVal));
            }
            case NodeType::FnMod:
            {
                const double a = evalNode(n.a, ctx);
                const double b = evalNode(n.b, ctx);
                if (std::abs(b) < 1e-15 || !std::isfinite(b)) return 0.0;
                const double r = std::fmod(a, b);
                return safeVal((r < 0.0) ? (r + std::abs(b)) : r);
            }
            case NodeType::FnFmod:
            {
                const double b = evalNode(n.b, ctx);
                if (std::abs(b) < 1e-15 || !std::isfinite(b)) return 0.0;
                return safeVal(std::fmod(evalNode(n.a, ctx), b));
            }
            case NodeType::FnStep:
                return (evalNode(n.b, ctx) >= evalNode(n.a, ctx)) ? 1.0 : 0.0;
            case NodeType::FnHypot:
                return safeVal(std::hypot(evalNode(n.a, ctx), evalNode(n.b, ctx)));
            case NodeType::FnCheb:
            {
                const double deg = std::clamp(evalNode(n.a, ctx), 0.0, 64.0);
                const double xIn = std::clamp(evalNode(n.b, ctx), -1.0, 1.0);
                return safeVal(std::cos(deg * std::acos(xIn)));
            }
            case NodeType::FnPulse:
            {
                const double phase = evalNode(n.a, ctx) / kTwoPi;
                const double frac = phase - std::floor(phase);
                const double pw = std::clamp(evalNode(n.b, ctx), 0.01, 0.99);
                return (frac < pw) ? 1.0 : -1.0;
            }

            case NodeType::FnClamp:
            {
                const double val = evalNode(n.a, ctx);
                const double b1 = evalNode(n.b, ctx);
                const double b2 = evalNode(n.c, ctx);
                return std::clamp(val, std::min(b1, b2), std::max(b1, b2));
            }
            case NodeType::FnLerp:
            {
                const double a = evalNode(n.a, ctx);
                const double b = evalNode(n.b, ctx);
                const double t = evalNode(n.c, ctx);
                return safeVal(a + (b - a) * t);
            }
            case NodeType::FnSmoothstep:
            {
                const double edge0 = evalNode(n.a, ctx);
                const double edge1 = evalNode(n.b, ctx);
                const double xIn   = evalNode(n.c, ctx);
                double diff = edge1 - edge0;
                if (std::abs(diff) < 1e-15) diff = (diff >= 0.0 ? 1e-15 : -1e-15);
                const double t = std::clamp((xIn - edge0) / diff, 0.0, 1.0);
                return safeVal(t * t * (3.0 - 2.0 * t));
            }

            case NodeType::FnMin:
            {
                double m = evalNode(varArgPool[n.varArgStart], ctx);
                for (uint16_t i = 1; i < n.varArgCount; ++i)
                    m = std::min(m, evalNode(varArgPool[n.varArgStart + i], ctx));
                return safeVal(m);
            }
            case NodeType::FnMax:
            {
                double m = evalNode(varArgPool[n.varArgStart], ctx);
                for (uint16_t i = 1; i < n.varArgCount; ++i)
                    m = std::max(m, evalNode(varArgPool[n.varArgStart + i], ctx));
                return safeVal(m);
            }
            case NodeType::FnSum:
            {
                double s = 0.0;
                for (uint16_t i = 0; i < n.varArgCount; ++i)
                    s += evalNode(varArgPool[n.varArgStart + i], ctx);
                return safeVal(s);
            }
            case NodeType::FnAvg:
            {
                double s = 0.0;
                for (uint16_t i = 0; i < n.varArgCount; ++i)
                    s += evalNode(varArgPool[n.varArgStart + i], ctx);
                return (n.varArgCount > 0) ? safeVal(s / static_cast<double>(n.varArgCount)) : 0.0;
            }
        }
        return 0.0;
    }
};
