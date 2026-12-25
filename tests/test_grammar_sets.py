"""Check grammar-set references independently; no C compiler is required."""

from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
PARSER = ROOT / "src" / "parser"
EPSILON = "EPS"
END_MARKER = "DOLLAR"


def is_nonterminal(symbol):
    return symbol.startswith("<") and symbol.endswith(">")


def parse_grammar(text):
    productions = {}
    for number, line in enumerate(text.splitlines(), 1):
        fields = line.split()
        if not fields:
            continue
        lhs, *rhs = fields
        if not is_nonterminal(lhs) or not rhs:
            raise ValueError(f"grammar line {number}: expected <nonterminal> rhs")
        if EPSILON in rhs and rhs != [EPSILON]:
            raise ValueError(f"grammar line {number}: EPS must stand alone")
        productions.setdefault(lhs, []).append(() if rhs == [EPSILON] else tuple(rhs))
    if not productions:
        raise ValueError("grammar has no productions")
    undefined = {
        symbol
        for alternatives in productions.values()
        for rhs in alternatives
        for symbol in rhs
        if is_nonterminal(symbol) and symbol not in productions
    }
    if undefined:
        raise ValueError(f"undefined nonterminals: {', '.join(sorted(undefined))}")
    return productions


def compute_sets(productions):
    """Return nullable, FIRST (including EPS), and FOLLOW for the first LHS start."""
    nullable = set()
    changed = True
    while changed:
        before = len(nullable)
        for lhs, alternatives in productions.items():
            if any(all(symbol in nullable for symbol in rhs) for rhs in alternatives):
                nullable.add(lhs)
        changed = len(nullable) != before

    first = {lhs: set() for lhs in productions}
    changed = True
    while changed:
        changed = False
        for lhs, alternatives in productions.items():
            before = len(first[lhs])
            for rhs in alternatives:
                for symbol in rhs:
                    first[lhs].update(first[symbol] if symbol in productions else {symbol})
                    if symbol not in nullable:
                        break
            changed |= len(first[lhs]) != before

    follow = {lhs: set() for lhs in productions}
    follow[next(iter(productions))].add(END_MARKER)
    changed = True
    while changed:
        changed = False
        for lhs, alternatives in productions.items():
            for rhs in alternatives:
                trailer = follow[lhs].copy()
                for symbol in reversed(rhs):
                    if symbol in productions:
                        before = len(follow[symbol])
                        follow[symbol].update(trailer)
                        changed |= len(follow[symbol]) != before
                        if symbol in nullable:
                            trailer = trailer | first[symbol]
                        else:
                            trailer = first[symbol].copy()
                    else:
                        trailer = {symbol}

    for lhs in nullable:
        first[lhs].add(EPSILON)
    return nullable, first, follow


def parse_reference(text):
    sets = {}
    for number, line in enumerate(text.splitlines(), 1):
        fields = line.split()
        if not fields:
            continue
        lhs, *tokens = fields
        if not is_nonterminal(lhs) or lhs in sets:
            raise ValueError(f"reference line {number}: invalid or duplicate label {lhs}")
        if any(not token.startswith("TK_") or len(token) == 3 for token in tokens):
            raise ValueError(f"reference line {number}: expected TK_ token names")
        if len(set(tokens)) != len(tokens):
            raise ValueError(f"reference line {number}: duplicate set members for {lhs}")
        sets[lhs] = {token.removeprefix("TK_") for token in tokens}
    return sets


def describe_difference(expected, actual):
    return (f"missing: {', '.join(sorted(expected - actual)) or '(none)'}; "
            f"extra: {', '.join(sorted(actual - expected)) or '(none)'}")


class GrammarReferenceTests(unittest.TestCase):
    def test_first_and_follow_references(self):
        grammar = parse_grammar((PARSER / "grammar.txt").read_text(encoding="utf-8"))
        _, first, follow = compute_sets(grammar)
        for name, expected in (("FIRST.txt", first), ("FOLLOW.txt", follow)):
            actual = parse_reference((PARSER / name).read_text(encoding="utf-8"))
            with self.subTest(reference=name, labels=True):
                self.assertEqual(set(expected), set(actual),
                                 f"{name} labels: "
                                 f"{describe_difference(set(expected), set(actual))}")
            for lhs in expected.keys() & actual.keys():
                with self.subTest(reference=name, nonterminal=lhs):
                    self.assertEqual(expected[lhs], actual[lhs],
                                     f"{name} {lhs}: "
                                     f"{describe_difference(expected[lhs], actual[lhs])}")


class GrammarSetAlgorithmTests(unittest.TestCase):
    def check_sets(self, text, nullable, first, follow):
        actual_nullable, actual_first, actual_follow = compute_sets(parse_grammar(text))
        self.assertEqual(actual_nullable, nullable)
        self.assertEqual(actual_first, first)
        self.assertEqual(actual_follow, follow)

    def test_nullable_chain_and_nullable_start(self):
        self.check_sets(
            "<S> <A> <B>\n<A> <C>\n<C> EPS\n<B> b\n<B> EPS",
            {"<S>", "<A>", "<B>", "<C>"},
            {"<S>": {"b", "EPS"}, "<A>": {"EPS"},
             "<B>": {"b", "EPS"}, "<C>": {"EPS"}},
            {"<S>": {"DOLLAR"}, "<A>": {"b", "DOLLAR"},
             "<B>": {"DOLLAR"}, "<C>": {"b", "DOLLAR"}},
        )

    def test_mutual_recursion(self):
        self.check_sets(
            "<S> <A> end\n<A> <B>\n<B> <A>\n<B> b\n<B> EPS",
            {"<A>", "<B>"},
            {"<S>": {"b", "end"}, "<A>": {"b", "EPS"},
             "<B>": {"b", "EPS"}},
            {"<S>": {"DOLLAR"}, "<A>": {"end"}, "<B>": {"end"}},
        )

    def test_repeated_nullable_symbols(self):
        self.check_sets(
            "<S> <A> <A> end\n<A> a\n<A> EPS",
            {"<A>"},
            {"<S>": {"a", "end"}, "<A>": {"a", "EPS"}},
            {"<S>": {"DOLLAR"}, "<A>": {"a", "end"}},
        )

    def test_left_recursion(self):
        self.check_sets(
            "<S> <S> plus <A>\n<S> <A>\n<A> a",
            set(),
            {"<S>": {"a"}, "<A>": {"a"}},
            {"<S>": {"DOLLAR", "plus"}, "<A>": {"DOLLAR", "plus"}},
        )

    def test_reference_format_validation(self):
        for text in ("<S> TK_a TK_a", "<S> a", "<S> TK_", "<S> TK_a\n<S> TK_b"):
            with self.subTest(text=text), self.assertRaises(ValueError):
                parse_reference(text)
        self.assertEqual(parse_reference("<S> TK_EPS TK_a\n<A>"),
                         {"<S>": {"EPS", "a"}, "<A>": set()})

    def test_difference_diagnostics(self):
        self.assertEqual(describe_difference({"TK_a"}, {"TK_b"}),
                         "missing: TK_a; extra: TK_b")


if __name__ == "__main__":
    unittest.main()
