import java.util.ArrayList;
import java.util.List;

/**
 * Day 6 — turning expression text into tokens.
 *
 * <p>The tokenizer works on Unicode code points so that every position it
 * reports is a line and a column counted in code points — the position a
 * text editor would show, also for expressions that contain Korean text or
 * emoji.
 *
 * <p>Rules: space and tab are blank; a line break ({@code \r\n}, bare
 * {@code \r} or {@code \n}) is one separator token and starts a new line; a
 * {@code #} starts a comment that runs to the end of the line; a number is a
 * run of ASCII digits, optionally followed by a point and at least one more
 * digit, with at most {@link Scaled#FRACTION_DIGITS} fraction digits; an
 * identifier starts with an ASCII letter or {@code _} and continues with
 * ASCII letters, digits or {@code _}; the operators are
 * {@code + - * / % ^ ( ) = ;}; anything else is an error at its own position.
 */
public final class Tokenizer {

    /** The kinds of token. */
    public enum Kind {
        NUMBER, IDENT, PLUS, MINUS, STAR, SLASH, PERCENT, CARET,
        LPAREN, RPAREN, EQUALS, SEP, EOF
    }

    /** One lexical unit and where it starts. */
    public record Token(Kind kind, String text, int line, int column, long units) {
    }

    private final int[] codePoints;
    private int pos;
    private int line = 1;
    private int column = 1;

    private Tokenizer(String text) {
        this.codePoints = text.codePoints().toArray();
    }

    /** Tokenizes {@code text}, throwing on a bad character. */
    public static List<Token> tokenize(String text) throws ExpressionException {
        return new Tokenizer(text).tokenize();
    }

    /** How a token is named in an error message. */
    public static String describe(Token token) {
        switch (token.kind()) {
            case EOF:
                return "end of input";
            case SEP:
                return "end of statement";
            case NUMBER:
                return "number '" + token.text() + "'";
            case IDENT:
                return "identifier '" + token.text() + "'";
            default:
                return "'" + token.text() + "'";
        }
    }

    private boolean atEnd() {
        return pos >= codePoints.length;
    }

    private int peek(int offset) {
        int index = pos + offset;
        return index < codePoints.length ? codePoints[index] : -1;
    }

    private void advance() {
        pos++;
        column++;
    }

    private void consumeNewline() {
        if (peek(0) == '\r' && peek(1) == '\n') {
            pos += 2;
        } else {
            pos += 1;
        }
        line++;
        column = 1;
    }

    private List<Token> tokenize() throws ExpressionException {
        List<Token> tokens = new ArrayList<>();
        while (!atEnd()) {
            int cp = codePoints[pos];

            if (cp == '#') {
                while (!atEnd() && codePoints[pos] != '\r' && codePoints[pos] != '\n') {
                    advance();
                }
                continue;
            }

            if (cp == ' ' || cp == '\t') {
                advance();
                continue;
            }

            if (cp == '\r' || cp == '\n') {
                tokens.add(new Token(Kind.SEP, new String(Character.toChars(cp)), line, column, 0));
                consumeNewline();
                continue;
            }

            if (isAsciiDigit(cp)) {
                tokens.add(number());
                continue;
            }

            if (isIdentStart(cp)) {
                tokens.add(identifier());
                continue;
            }

            Kind kind = singleKind(cp);
            if (kind != null) {
                tokens.add(new Token(kind, new String(Character.toChars(cp)), line, column, 0));
                advance();
                continue;
            }

            throw unexpectedCharacter(cp);
        }
        tokens.add(new Token(Kind.EOF, "", line, column, 0));
        return tokens;
    }

    private static boolean isAsciiDigit(int cp) {
        return cp >= '0' && cp <= '9';
    }

    private static boolean isIdentStart(int cp) {
        return (cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z') || cp == '_';
    }

    private static boolean isIdentPart(int cp) {
        return isIdentStart(cp) || isAsciiDigit(cp);
    }

    private static Kind singleKind(int cp) {
        switch (cp) {
            case '+':
                return Kind.PLUS;
            case '-':
                return Kind.MINUS;
            case '*':
                return Kind.STAR;
            case '/':
                return Kind.SLASH;
            case '%':
                return Kind.PERCENT;
            case '^':
                return Kind.CARET;
            case '(':
                return Kind.LPAREN;
            case ')':
                return Kind.RPAREN;
            case '=':
                return Kind.EQUALS;
            case ';':
                return Kind.SEP;
            default:
                return null;
        }
    }

    private ExpressionException unexpectedCharacter(int cp) {
        if (cp < 0x20 || cp == 0x7F) {
            return new ExpressionException(line, column,
                    String.format("unexpected control character U+%04X.", cp));
        }
        return new ExpressionException(line, column,
                "unexpected character '" + new String(Character.toChars(cp)) + "'.");
    }

    private Token number() throws ExpressionException {
        int startLine = line;
        int startColumn = column;
        int start = pos;
        long whole = 0;
        while (!atEnd() && isAsciiDigit(codePoints[pos])) {
            long digit = codePoints[pos] - '0';
            if (whole > (Scaled.MAX_MAGNITUDE - digit) / 10) {
                throw new ExpressionException(startLine, startColumn, "number is too large.");
            }
            whole = whole * 10 + digit;
            advance();
        }

        long fraction = 0;
        int fractionDigits = 0;
        if (peek(0) == '.') {
            int dotLine = line;
            int dotColumn = column;
            advance();
            if (atEnd() || !isAsciiDigit(codePoints[pos])) {
                throw new ExpressionException(dotLine, dotColumn,
                        "expected a digit after the decimal point.");
            }
            while (!atEnd() && isAsciiDigit(codePoints[pos])) {
                if (fractionDigits == Scaled.FRACTION_DIGITS) {
                    throw new ExpressionException(line, column,
                            "too many fraction digits (limit 6).");
                }
                fraction = fraction * 10 + (codePoints[pos] - '0');
                fractionDigits++;
                advance();
            }
        }

        if (fractionDigits < Scaled.FRACTION_DIGITS) {
            for (int i = fractionDigits; i < Scaled.FRACTION_DIGITS; i++) {
                fraction *= 10;
            }
        }

        long units = whole * Scaled.SCALE + fraction;
        if (units > Scaled.MAX_UNITS) {
            throw new ExpressionException(startLine, startColumn, "number is too large.");
        }
        return new Token(Kind.NUMBER, new String(codePoints, start, pos - start),
                startLine, startColumn, units);
    }

    private Token identifier() {
        int startLine = line;
        int startColumn = column;
        int start = pos;
        while (!atEnd() && isIdentPart(codePoints[pos])) {
            advance();
        }
        return new Token(Kind.IDENT, new String(codePoints, start, pos - start),
                startLine, startColumn, 0);
    }
}
