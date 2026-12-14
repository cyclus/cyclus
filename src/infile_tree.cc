// Implements class for querying XML snippets
#include <iostream>
#include <sstream>

#include <libxml++/libxml++.h>
#include <boost/lexical_cast.hpp>

#include "error.h"
#include "infile_tree.h"

namespace cyclus {

#if LIBXMLXX_MAJOR_VERSION == 2
typedef xmlpp::NodeSet NodeSet;
typedef xmlpp::Node::NodeList const_NodeList;
#else
typedef xmlpp::Node::NodeSet NodeSet;
typedef xmlpp::Node::const_NodeList const_NodeList;
#endif

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
InfileTree::InfileTree(XMLParser& parser) : current_node_(0) {
  current_node_ = parser.Document()->get_root_node();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
InfileTree::InfileTree(xmlpp::Node* node) : current_node_(0) {
  current_node_ = node;
}

InfileTree::~InfileTree() {
  while (!spawned_children_.empty()) {
    InfileTree* qe_child = *spawned_children_.begin();
    spawned_children_.erase(spawned_children_.begin());
    if (qe_child) {
      delete qe_child;
    }
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
int InfileTree::NElements() {
  using xmlpp::Element;
  int n = 0;
  const xmlpp::Node::NodeList nodelist = current_node_->get_children();
  xmlpp::Node::NodeList::const_iterator it;
  for (it = nodelist.begin(); it != nodelist.end(); it++) {
    const Element* element = dynamic_cast<const Element*>(*it);
    if (element) {
      n++;
    }
  }
  return n;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
int InfileTree::NMatches(std::string query) {
  return current_node_->find(query).size();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
std::string InfileTree::GetString(std::string query, int index) {
  using xmlpp::Element;
  using xmlpp::Node;
  using xmlpp::TextNode;
  const NodeSet nodeset = current_node_->find(query);
  if (nodeset.empty()) {
    throw KeyError("Could not find a node by the name: " + query);
  }

  if (nodeset.size() < index + 1) {
    throw ValueError("Index exceeds number of nodes in query: " + query);
  }

  const Element* element = dynamic_cast<const Element*>(nodeset.at(index));

  if (!element) {
    throw CastError("Node: " + nodeset.at(index)->get_name() +
                    " is not an Element node.");
  }

  const const_NodeList nodelist = element->get_children();
  if (nodelist.size() != 1) {
    throw ValueError("Element node " + element->get_name() +
                     " has more content than expected.");
  }

  const TextNode* text =
      dynamic_cast<const xmlpp::TextNode*>(element->get_children().front());

  if (!text) {
    throw CastError("Node: " + element->get_name() + " is not a Text node.");
  }

  return text->get_content();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void InfileTree::ThrowRangeError(const std::string& query, int index,
                                 const std::string& interval) {
  std::string value = GetString(query, index);
  boost::trim(value);
  std::string path = current_node_->find(query).at(index)->get_path();
  throw ValidationError(path + ": supplied value " + value +
                        " is outside the inclusive range " + interval);
}

std::string InfileTree::GetElementName(int index) {
  using xmlpp::Node;

  std::vector<xmlpp::Element*> elements;
  const Node::NodeList nodelist = current_node_->get_children();
  Node::NodeList::const_iterator it;
  for (it = nodelist.begin(); it != nodelist.end(); it++) {
    xmlpp::Element* element = dynamic_cast<xmlpp::Element*>(*it);
    if (element) {
      elements.push_back(element);
    }
  }
  if (elements.size() < index + 1) {
    throw ValueError("Index exceeds number of elements in node: " +
                     current_node_->get_name());
  }
  return elements.at(index)->get_name();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
InfileTree* InfileTree::GetEngineFromQuery(std::string query, int index) {
  using xmlpp::Node;

  const NodeSet nodeset = current_node_->find(query);

  if (nodeset.size() < index + 1) {
    throw ValueError("Index exceeds number of nodes in query: " + query);
  }

  xmlpp::Element* element = dynamic_cast<xmlpp::Element*>(nodeset.at(index));

  if (!element) {
    throw CastError("Node: " + nodeset.at(index)->get_name() +
                    " is not an Element node.");
  }

  return new InfileTree(element);
}

InfileTree* InfileTree::SubTree(std::string query, int index) {
  InfileTree* qe_child = GetEngineFromQuery(query, index);
  spawned_children_.insert(qe_child);
  return qe_child;
}

}  // namespace cyclus
