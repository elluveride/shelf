"""The one price table (USD per million tokens). Everything that turns tokens into money goes through cost_usd().

Source: Anthropic list price for Claude Opus 5.5 (platform.claude.com/docs, models/opus-5-5, Sep 2026):
$4 input, $20 output, $5 five-minute cache write, $0.20 cache read. Re-check when the model changes.
Other models: platform.claude.com/docs/en/about-claude/pricing (checked Dec 2026).
"""

PRICES = {
    "claude-opus-5-5": {"input": 4.00, "output": 20.00, "cache_write": 5.00, "cache_read": 0.20},
    # the other models System Settings > Jarvis > Model offers (same source, pricing page, Dec 2026)
    "claude-fable-5-2": {"input": 8.00, "output": 40.00, "cache_write": 10.00, "cache_read": 0.20},
    "claude-sonnet-5-5": {"input": 2.00, "output": 10.00, "cache_write": 2.50, "cache_read": 0.10},
    # Haiku 5.5 costs 5x for prompts over 100,000 tokens (the "long" rates)
    "claude-haiku-5-5": {"input": 0.10, "output": 0.50, "cache_write": 0.125, "cache_read": 0.01,
                         "long_above": 100_000,
                         "long": {"input": 0.50, "output": 2.50, "cache_write": 0.625, "cache_read": 0.05}},
}
# Unknown models are billed at the most expensive known rate, so the cap errs on the safe side.
_FALLBACK = max(PRICES.values(), key=lambda p: p["output"])

# Server-side web search is billed per search on top of tokens ($10 per 1000).
WEB_SEARCH_USD = 0.01


def rates(model: str) -> dict:
    return PRICES.get(model, _FALLBACK)


def cost_usd(model: str, input_tokens: int = 0, output_tokens: int = 0, cache_write_tokens: int = 0,
             cache_read_tokens: int = 0, web_searches: int = 0) -> float:
    r = rates(model)
    prompt = input_tokens + cache_write_tokens + cache_read_tokens
    if "long" in r and prompt > r["long_above"]:
        r = r["long"]
    return (input_tokens * r["input"] + output_tokens * r["output"] + cache_write_tokens * r["cache_write"]
            + cache_read_tokens * r["cache_read"]) / 1_000_000 + web_searches * WEB_SEARCH_USD
