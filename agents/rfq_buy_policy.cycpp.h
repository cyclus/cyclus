// Includes one incoming RFQ port in a DES demo archetype. Like Cycamore's
// policy snippets, this file goes inside the class so cycpp sees its fields
// as inputs on the owning archetype.

#pragma cyclus var {"doc": "Commodity requested through the input port."}
std::string incommod;

#pragma cyclus var {"doc": "Maximum mass requested per RFQ round, in kg."}
double max_per_round = 0;

#pragma cyclus var {"doc": "Seconds to collect offers. Positive."}
int64_t quote_window = 0;

#pragma cyclus var {"doc": "Retry delay in seconds. Must be positive."}
int64_t retry_delay = 0;

toolkit::RfqBuyPolicy in_policy_;

// cycpp sees included fields when it reads the preprocessed input. Its
// generated header keeps the include, so the snippet supplies the shape
// members referenced by the generated state methods.
std::vector<int> cycpp_shape_incommod;
std::vector<int> cycpp_shape_max_per_round;
std::vector<int> cycpp_shape_quote_window;
std::vector<int> cycpp_shape_retry_delay;

// EnterNotify wires the port. The owning agent's Build starts the first
// round once, after it has entered the simulation.
void StartBuying(toolkit::ResBuf<Material>& buffer) {
  in_policy_.Init(this, &buffer, "in", incommod, max_per_round,
                  Duration::Seconds(quote_window),
                  Duration::Seconds(retry_delay));
  in_policy_.Start();
}
