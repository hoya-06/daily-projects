import java.util.ArrayList;
import java.util.List;

/**
 * Day 6 — the parser: token list in, syntax tree out.
 *
 * <p>The grammar, lowest precedence first:
 *
 * <pre>
 * program        := statement? (SEP statement?)*
 * statement      := IDENT '=' expression | expression
 * expression     := additive
 * additive       := multiplicative (('+' | '-') multiplicative)*
 * multiplicative := unary (('*' | '/' | '%') unary)*
 * unary          := ('+' | '-') unary | power
 * power          := primary ('^' unary)?
 * primary        := NUMBER | IDENT | '(' expression ')'
 * </pre>
 *
 * <p>{@code ^} is right-associative and binds tighter than a leading minus:
 * {@code -2 ^ 2} is {@code -(2 ^ 2)}. The right side of {@code ^} is a
 * unary, so {@code 2 ^ -1} is allowed.
 *
 * <p>The parser builds a tree and never evaluates anything: a syntax error
 * later in the program is reported before an arithmetic error earlier in it.
 */
public final class Parser {

    /** An expression node. */
    public sealed interface Expression permits NumberNode, VariableNode, UnaryNode, BinaryNode {
    }

    /** A literal, already scaled to units of 1e-6. */
    public record NumberNode(long units) implements Expression {
    }

    /** A read of a variable. */
    public record VariableNode(String name, int line, int column) implements Expression {
    }

    /** A prefix {@code +} or {@code -}. */
    public record UnaryNode(char op, Expression operand, int line, int column)
            implements Expression {
    }

    /** An infix operator, with the position of the operator itself. */
    public record BinaryNode(char op, Expression left, Expression right, int line, int column)
            implements Expression {
    }

    /** A statement. */
    public sealed interface Statement permits Assignment, ExpressionStatement {
    }

    /** {@code name = expression}; produces no printed result. */
    public record Assignment(String name, Expression expression, int line, int column)
            implements Statement {
    }

    /** A bare expression; its value is printed. */
    public record ExpressionStatement(Expression expression) implements Statement {
    }

    private final List<Tokenizer.Token> tokens;
    private int pos;

    private Parser(List<Tokenizer.Token> tokens) {
        this.tokens = tokens;
    }

    /** Parses a token list into statements. */
    public static List<Statement> parseProgram(List<Tokenizer.Token> tokens)
            throws ExpressionException {
        return new Parser(tokens).parseProgram();
    }

    private Tokenizer.Token current() {
        return tokens.get(pos);
    }

    private Tokenizer.Token advance() {
        Tokenizer.Token token = tokens.get(pos);
        if (token.kind() != Tokenizer.Kind.EOF) {
            pos++;
        }
        return token;
    }

    private boolean check(Tokenizer.Kind kind) {
        return current().kind() == kind;
    }

    private ExpressionException unexpected(Tokenizer.Token token) {
        return new ExpressionException(token.line(), token.column(),
                "unexpected " + Tokenizer.describe(token) + ".");
    }

    private List<Statement> parseProgram() throws ExpressionException {
        List<Statement> statements = new ArrayList<>();
        while (true) {
            while (check(Tokenizer.Kind.SEP)) {
                advance();
            }
            if (check(Tokenizer.Kind.EOF)) {
                break;
            }
            statements.add(parseStatement());
            if (!check(Tokenizer.Kind.SEP) && !check(Tokenizer.Kind.EOF)) {
                throw unexpected(current());
            }
        }
        return statements;
    }

    private Statement parseStatement() throws ExpressionException {
        Tokenizer.Token first = current();
        Tokenizer.Token second = pos + 1 < tokens.size() ? tokens.get(pos + 1) : null;
        if (first.kind() == Tokenizer.Kind.IDENT
                && second != null
                && second.kind() == Tokenizer.Kind.EQUALS) {
            advance();
            advance();
            Expression expression = parseExpression();
            return new Assignment(first.text(), expression, first.line(), first.column());
        }
        return new ExpressionStatement(parseExpression());
    }

    private Expression parseExpression() throws ExpressionException {
        return parseAdditive();
    }

    private Expression parseAdditive() throws ExpressionException {
        Expression left = parseMultiplicative();
        while (check(Tokenizer.Kind.PLUS) || check(Tokenizer.Kind.MINUS)) {
            Tokenizer.Token operator = advance();
            Expression right = parseMultiplicative();
            left = new BinaryNode(operatorText(operator), left, right,
                    operator.line(), operator.column());
        }
        return left;
    }

    private Expression parseMultiplicative() throws ExpressionException {
        Expression left = parseUnary();
        while (check(Tokenizer.Kind.STAR)
                || check(Tokenizer.Kind.SLASH)
                || check(Tokenizer.Kind.PERCENT)) {
            Tokenizer.Token operator = advance();
            Expression right = parseUnary();
            left = new BinaryNode(operatorText(operator), left, right,
                    operator.line(), operator.column());
        }
        return left;
    }

    private Expression parseUnary() throws ExpressionException {
        if (check(Tokenizer.Kind.PLUS) || check(Tokenizer.Kind.MINUS)) {
            Tokenizer.Token operator = advance();
            Expression operand = parseUnary();
            return new UnaryNode(operatorText(operator), operand,
                    operator.line(), operator.column());
        }
        return parsePower();
    }

    private Expression parsePower() throws ExpressionException {
        Expression base = parsePrimary();
        if (check(Tokenizer.Kind.CARET)) {
            Tokenizer.Token operator = advance();
            Expression exponent = parseUnary();
            return new BinaryNode('^', base, exponent, operator.line(), operator.column());
        }
        return base;
    }

    private Expression parsePrimary() throws ExpressionException {
        Tokenizer.Token token = current();
        if (token.kind() == Tokenizer.Kind.NUMBER) {
            advance();
            return new NumberNode(token.units());
        }
        if (token.kind() == Tokenizer.Kind.IDENT) {
            advance();
            return new VariableNode(token.text(), token.line(), token.column());
        }
        if (token.kind() == Tokenizer.Kind.LPAREN) {
            advance();
            Expression expression = parseExpression();
            if (!check(Tokenizer.Kind.RPAREN)) {
                Tokenizer.Token found = current();
                throw new ExpressionException(found.line(), found.column(),
                        "expected ')' but found " + Tokenizer.describe(found) + ".");
            }
            advance();
            return expression;
        }
        throw unexpected(token);
    }

    private static char operatorText(Tokenizer.Token token) {
        return token.text().charAt(0);
    }
}
