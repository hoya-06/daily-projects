import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;

/**
 * Day 6 — walking the syntax tree and computing values.
 *
 * <p>Statements run in order in one shared environment, so a variable assigned
 * on one line is visible on the next. An assignment stores its value and
 * prints nothing; an expression statement produces one result.
 *
 * <p>Errors carry the position of the token that caused them: an undefined
 * variable is reported at the identifier, an overflow or division by zero at
 * the operator.
 */
public final class Evaluator {

    private final Map<String, Long> variables = new LinkedHashMap<>();

    public Map<String, Long> variables() {
        return variables;
    }

    /** Runs every statement and returns the values of expression statements. */
    public List<Long> run(List<Parser.Statement> statements) throws ExpressionException {
        List<Long> results = new ArrayList<>();
        for (Parser.Statement statement : statements) {
            if (statement instanceof Parser.Assignment assignment) {
                variables.put(assignment.name(), evaluate(assignment.expression()));
            } else if (statement instanceof Parser.ExpressionStatement expressionStatement) {
                results.add(evaluate(expressionStatement.expression()));
            }
        }
        return results;
    }

    private long evaluate(Parser.Expression node) throws ExpressionException {
        if (node instanceof Parser.NumberNode number) {
            return number.units();
        }
        if (node instanceof Parser.VariableNode variable) {
            Long value = variables.get(variable.name());
            if (value == null) {
                throw new ExpressionException(variable.line(), variable.column(),
                        "undefined variable '" + variable.name() + "'.");
            }
            return value;
        }
        if (node instanceof Parser.UnaryNode unary) {
            long value = evaluate(unary.operand());
            if (unary.op() == '+') {
                return value;
            }
            try {
                return Scaled.negate(value);
            } catch (Scaled.Fault fault) {
                throw new ExpressionException(unary.line(), unary.column(), fault.getMessage());
            }
        }
        if (node instanceof Parser.BinaryNode binary) {
            long left = evaluate(binary.left());
            long right = evaluate(binary.right());
            try {
                switch (binary.op()) {
                    case '+':
                        return Scaled.add(left, right);
                    case '-':
                        return Scaled.subtract(left, right);
                    case '*':
                        return Scaled.multiply(left, right);
                    case '/':
                        return Scaled.divide(left, right);
                    case '%':
                        return Scaled.modulo(left, right);
                    default:
                        return Scaled.power(left, right);
                }
            } catch (Scaled.Fault fault) {
                throw new ExpressionException(binary.line(), binary.column(), fault.getMessage());
            }
        }
        throw new ExpressionException(1, 1, "internal error: unknown expression node.");
    }
}
