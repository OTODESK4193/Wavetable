#pragma once
#include <string>
#include <vector>
#include <cmath>
#include <algorithm>
#include <cctype>
#include <stdexcept>
#include <random>

class FormulaParser {
public:
    FormulaParser() = default;

    bool setFormula(const std::string& formulaStr) {
        formula = "";
        for (char c : formulaStr) {
            if (!std::isspace(static_cast<unsigned char>(c))) {
                formula += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
        }
        return !formula.empty();
    }

    double evaluate(double xVal, double yVal) {
        x = xVal;
        y = yVal;
        pos = 0;
        try {
            double result = parseExpression();
            return (std::isnan(result) || !std::isfinite(result)) ? 0.0 : result;
        }
        catch (...) {
            return 0.0;
        }
    }

    // ★ 追加: "v" 変数（前段の値）付きの評価。Stock Morph の MOD 後処理など、
    //   数式ではなく既存のサンプル値を x/y と一緒に式へ渡したい場合に使う。
    double evaluate(double xVal, double yVal, double vVal) {
        v = vVal;
        return evaluate(xVal, yVal);
    }

    bool validate(std::string& outErrorMessage) {
        pos = 0;
        x = 0.0;
        y = 0.0;
        try {
            parseExpression();
            if (pos < formula.length()) {
                outErrorMessage = "Syntax error: Extra characters at end: " + formula.substr(pos);
                return false;
            }
            return true;
        }
        catch (const std::exception& e) {
            outErrorMessage = e.what();
            return false;
        }
        catch (...) {
            outErrorMessage = "Syntax error or undefined function.";
            return false;
        }
    }

private:
    std::string formula;
    size_t pos = 0;
    double x = 0.0;
    double y = 0.0;
    double v = 0.0; // ★ 追加: Stock Morph の MOD 後処理用（"v" = 前段の値）

    static inline double safeVal(double v) {
        return (std::isnan(v) || !std::isfinite(v)) ? 0.0 : v;
    }

    char peek() const {
        if (pos < formula.length()) return formula[pos];
        return '\0';
    }

    char get() {
        if (pos < formula.length()) return formula[pos++];
        return '\0';
    }

    void consume(char expected) {
        if (get() != expected) {
            throw std::runtime_error("Unexpected character");
        }
    }

    char peekAhead(size_t offset = 0) const {
        if (pos + offset < formula.length()) return formula[pos + offset];
        return '\0';
    }

    double parseExpression() {
        return parseTernary();
    }

    double parseTernary() {
        double cond = parseLogicalOr();
        if (peek() == '?') {
            consume('?');
            double trueVal = parseTernary();
            consume(':');
            double falseVal = parseTernary();
            return (std::abs(cond) > 1e-9) ? trueVal : falseVal;
        }
        return cond;
    }

    double parseLogicalOr() {
        double result = parseLogicalAnd();
        while (peek() == '|' && peekAhead(1) == '|') {
            consume('|'); consume('|');
            double right = parseLogicalAnd();
            result = (std::abs(result) > 1e-9 || std::abs(right) > 1e-9) ? 1.0 : 0.0;
        }
        return result;
    }

    double parseLogicalAnd() {
        double result = parseEquality();
        while (peek() == '&' && peekAhead(1) == '&') {
            consume('&'); consume('&');
            double right = parseEquality();
            result = (std::abs(result) > 1e-9 && std::abs(right) > 1e-9) ? 1.0 : 0.0;
        }
        return result;
    }

    double parseEquality() {
        double result = parseRelational();
        while (true) {
            if (peek() == '=' && peekAhead(1) == '=') {
                consume('='); consume('=');
                double right = parseRelational();
                result = (std::abs(result - right) < 1e-9) ? 1.0 : 0.0;
            }
            else if (peek() == '!' && peekAhead(1) == '=') {
                consume('!'); consume('=');
                double right = parseRelational();
                result = (std::abs(result - right) >= 1e-9) ? 1.0 : 0.0;
            }
            else {
                break;
            }
        }
        return result;
    }

    double parseRelational() {
        double result = parseAdditive();
        while (true) {
            if (peek() == '<' && peekAhead(1) == '=') {
                consume('<'); consume('=');
                double right = parseAdditive();
                result = (result <= right + 1e-9) ? 1.0 : 0.0;
            }
            else if (peek() == '>' && peekAhead(1) == '=') {
                consume('>'); consume('=');
                double right = parseAdditive();
                result = (result >= right - 1e-9) ? 1.0 : 0.0;
            }
            else if (peek() == '<') {
                consume('<');
                double right = parseAdditive();
                result = (result < right) ? 1.0 : 0.0;
            }
            else if (peek() == '>') {
                consume('>');
                double right = parseAdditive();
                result = (result > right) ? 1.0 : 0.0;
            }
            else {
                break;
            }
        }
        return result;
    }

    double parseAdditive() {
        double result = parseTerm();
        while (true) {
            char c = peek();
            if (c == '+') {
                consume('+');
                result += parseTerm();
            }
            else if (c == '-') {
                consume('-');
                result -= parseTerm();
            }
            else {
                break;
            }
        }
        return safeVal(result);
    }

    double parseTerm() {
        double result = parseFactor();
        while (true) {
            char c = peek();
            if (c == '*') {
                consume('*');
                result *= parseFactor();
            }
            else if (c == '/') {
                consume('/');
                double denom = parseFactor();
                result = (denom == 0.0 || !std::isfinite(denom)) ? 0.0 : safeVal(result / denom);
            }
            else {
                break;
            }
        }
        return safeVal(result);
    }

    double parseFactor() {
        if (peek() == '+') {
            consume('+');
            return parseFactor();
        }
        if (peek() == '-') {
            consume('-');
            return -parseFactor();
        }

        double result = parsePrimary();
        if (peek() == '^') {
            consume('^');
            double expVal = parseFactor();
            if (result < 0.0 && std::floor(expVal) != expVal) result = 0.0;
            else result = safeVal(std::pow(result, expVal));
        }
        return safeVal(result);
    }

    double parsePrimary() {
        char c = peek();

        if (c == '(') {
            consume('(');
            double result = parseExpression();
            consume(')');
            return result;
        }

        if (std::isdigit(static_cast<unsigned char>(c)) || c == '.') {
            std::string numStr = "";
            while (std::isdigit(static_cast<unsigned char>(peek())) || peek() == '.') {
                numStr += get();
            }
            // 科学表記 (e.g. 1e-3, 2.5e+10) 対応
            if (peek() == 'e' || peek() == 'E') {
                numStr += get();
                if (peek() == '+' || peek() == '-') numStr += get();
                while (std::isdigit(static_cast<unsigned char>(peek()))) numStr += get();
            }
            try {
                return safeVal(std::stod(numStr));
            }
            catch (...) {
                return 0.0;
            }
        }

        if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
            std::string name = "";
            while (std::isalpha(static_cast<unsigned char>(peek())) || peek() == '_' || std::isdigit(static_cast<unsigned char>(peek()))) {
                name += get();
            }

            if (name == "x") return x;
            if (name == "y") return y;
            if (name == "v") return v;
            if (name == "pi") return 3.14159265358979323846;
            if (name == "e") return 2.71828182845904523536;
            if (name == "tau") return 6.28318530717958647692;

            if (peek() == '(') {
                consume('(');
                std::vector<double> args;
                args.push_back(parseExpression());
                while (peek() == ',') {
                    consume(',');
                    args.push_back(parseExpression());
                }
                consume(')');

                if (name == "sin" && args.size() >= 1) return safeVal(std::sin(args[0]));
                if (name == "cos" && args.size() >= 1) return safeVal(std::cos(args[0]));
                if (name == "tan" && args.size() >= 1) return safeVal(std::tan(args[0]));
                if (name == "sinh" && args.size() >= 1) return safeVal(std::sinh(std::clamp(args[0], -700.0, 700.0)));
                if (name == "cosh" && args.size() >= 1) return safeVal(std::cosh(std::clamp(args[0], -700.0, 700.0)));
                if (name == "tanh" && args.size() >= 1) return safeVal(std::tanh(args[0]));
                if (name == "asin" && args.size() >= 1) return safeVal(std::asin(std::clamp(args[0], -1.0, 1.0)));
                if (name == "acos" && args.size() >= 1) return safeVal(std::acos(std::clamp(args[0], -1.0, 1.0)));
                if (name == "atan" && args.size() >= 1) return safeVal(std::atan(args[0]));
                if (name == "atan2" && args.size() >= 2) return safeVal(std::atan2(args[0], args[1]));
                if (name == "abs" && args.size() >= 1) return std::abs(args[0]);
                if (name == "sqrt" && args.size() >= 1) return safeVal(std::sqrt(std::max(0.0, args[0])));
                if (name == "cbrt" && args.size() >= 1) return safeVal(std::cbrt(args[0]));
                if (name == "exp" && args.size() >= 1) return safeVal(std::exp(std::clamp(args[0], -700.0, 700.0)));
                if (name == "exp2" && args.size() >= 1) return safeVal(std::exp2(std::clamp(args[0], -1022.0, 1023.0)));
                if (name == "log" && args.size() >= 1) return safeVal(std::log(std::max(1e-300, args[0])));
                if (name == "log2" && args.size() >= 1) return safeVal(std::log2(std::max(1e-300, args[0])));
                if (name == "log10" && args.size() >= 1) return safeVal(std::log10(std::max(1e-300, args[0])));
                if (name == "sgn" && args.size() >= 1) return (args[0] > 0.0) ? 1.0 : ((args[0] < 0.0) ? -1.0 : 0.0);
                if (name == "sign" && args.size() >= 1) return (args[0] > 0.0) ? 1.0 : ((args[0] < 0.0) ? -1.0 : 0.0);
                if (name == "max" && args.size() >= 2) return std::max(args[0], args[1]);
                if (name == "min" && args.size() >= 2) return std::min(args[0], args[1]);
                if (name == "pow" && args.size() >= 2) {
                    if (args[0] < 0.0 && std::floor(args[1]) != args[1]) return 0.0;
                    return safeVal(std::pow(args[0], args[1]));
                }
                if (name == "mod" && args.size() >= 2) {
                    double a = args[0];
                    double b = args[1];
                    if (b == 0.0 || !std::isfinite(b)) return 0.0;
                    double r = std::fmod(a, b);
                    return safeVal((r < 0.0) ? (r + std::abs(b)) : r);
                }
                if (name == "fmod" && args.size() >= 2) {
                    if (args[1] == 0.0 || !std::isfinite(args[1])) return 0.0;
                    return safeVal(std::fmod(args[0], args[1]));
                }
                if (name == "floor" && args.size() >= 1) return safeVal(std::floor(args[0]));
                if (name == "ceil" && args.size() >= 1) return safeVal(std::ceil(args[0]));
                if (name == "round" && args.size() >= 1) return safeVal(std::round(args[0]));
                if (name == "trunc" && args.size() >= 1) return safeVal(std::trunc(args[0]));
                if (name == "frac" && args.size() >= 1) return safeVal(args[0] - std::floor(args[0]));
                if (name == "clamp" && args.size() >= 3) {
                    double lo = std::min(args[1], args[2]);
                    double hi = std::max(args[1], args[2]);
                    return std::clamp(args[0], lo, hi);
                }
                if (name == "lerp" && args.size() >= 3) return safeVal(args[0] + (args[1] - args[0]) * args[2]);
                if (name == "step" && args.size() >= 2) return (args[1] >= args[0]) ? 1.0 : 0.0;
                if (name == "smoothstep" && args.size() >= 3) {
                    double edge0 = args[0];
                    double edge1 = args[1];
                    double x_in = args[2];
                    double diff = edge1 - edge0;
                    if (std::abs(diff) < 1e-15) diff = (diff >= 0 ? 1e-15 : -1e-15);
                    double t = std::clamp((x_in - edge0) / diff, 0.0, 1.0);
                    return safeVal(t * t * (3.0 - 2.0 * t));
                }
                if (name == "rnd" && args.size() >= 1) {
                    static std::random_device rd;
                    static std::mt19937 gen(rd());
                    static std::uniform_real_distribution<double> dis(0.0, 1.0);
                    return safeVal(dis(gen) * args[0]);
                }
                if (name == "noise" && args.size() >= 1) {
                    uint32_t h = static_cast<uint32_t>(args[0] * 12345.6789);
                    h ^= h >> 16; h *= 0x45d9f3b; h ^= h >> 16;
                    return (double)(h & 0x7FFFFFFF) / (double)0x7FFFFFFF * 2.0 - 1.0;
                }
                if (name == "hypot" && args.size() >= 2) return safeVal(std::hypot(args[0], args[1]));
                throw std::runtime_error("Unknown function: " + name);
            }
            throw std::runtime_error("Unknown variable: " + name);
        }

        throw std::runtime_error("Unexpected token");
    }
};
