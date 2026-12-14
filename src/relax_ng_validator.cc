/* relaxngvalidator.cpp
 * this class is agented off of the schemavalidator in libxml++
 * here is their license statement:
 *
 * libxml++ and this file are copyright (C) 2000 by Ari Johnson,
 * (C) 2002-2004 by the libxml dev team and
 * are covered by the GNU Lesser General Public License, which should be
 * included with libxml++ as the file COPYING.
 */

#include "relax_ng_validator.h"

#include <libxml/xmlerror.h>
#include <libxml/relaxng.h>
#include <libxml++/document.h>
#include <libxml++/parsers/domparser.h>
#include <boost/algorithm/string/trim.hpp>
#include <memory>

#include "error.h"

namespace cyclus {

namespace {

std::string XmlString(xmlChar* owned) {
  std::unique_ptr<xmlChar, xmlFreeFunc> text(owned, xmlFree);
  return text ? reinterpret_cast<const char*>(text.get()) : "";
}

// Look up a directly declared datatype in the inline RNG schema. With refs,
// choices, or ambiguous declarations, leave interpretation to libxml2.
std::string FacetDetails(xmlNodePtr node, const Glib::ustring& schema) {
  std::string query;
  size_t depth = 0;
  for (; node && node->type == XML_ELEMENT_NODE; node = node->parent) {
    if (node->ns) return "";
    query = "//rng:element[@name='" +
            std::string(reinterpret_cast<const char*>(node->name)) + "']" + query;
    ++depth;
  }
  xmlpp::DomParser parser;
  parser.parse_memory(schema);
  const xmlpp::Node::PrefixNsMap ns = {
      {"rng", "http://relaxng.org/ns/structure/1.0"}};
  query += "[count(ancestor::rng:element)=" + std::to_string(depth - 1) + "]";
  auto fields = parser.get_document()->get_root_node()->find(query, ns);
  if (fields.size() != 1) return "";
  auto facets = fields.front()->find("rng:data/rng:param", ns);
  std::string details;
  for (auto facet : facets) {
    auto param = static_cast<const xmlpp::Element*>(facet);
    if (auto text = param->get_child_text()) {
      details += " " + param->get_attribute_value("name") + "=" +
                 text->get_content();
    }
  }
  return details;
}

struct ValidationFailure {
  xmlNodePtr node = nullptr;
  std::string message;

  std::string Describe(const Glib::ustring& schema) const {
    std::string detail = "Document failed schema validation";
    if (node && node->type == XML_ELEMENT_NODE) {
      detail += " at " + XmlString(xmlGetNodePath(node));
      if (!xmlChildElementCount(node)) {
        detail += ": supplied value '" +
                  boost::trim_copy(XmlString(xmlNodeGetContent(node))) + "'";
        if (!schema.empty()) {
          std::string facets = FacetDetails(node, schema);
          if (!facets.empty()) detail += ", schema requires" + facets;
        }
      }
    }
    if (!message.empty()) detail += " (" + boost::trim_copy(message) + ")";
    return detail;
  }
};

}  // namespace

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
RelaxNGValidator::RelaxNGValidator() : schema_(0), valid_context_(0) {}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
RelaxNGValidator::~RelaxNGValidator() {
  release_underlying();
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void RelaxNGValidator::parse_context(xmlRelaxNGParserCtxtPtr context) {
  release_underlying();  // Free any existing info
  schema_ = xmlRelaxNGParse(context);
  if (!schema_) {
    throw ValidationError("Schema could not be parsed");
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void RelaxNGValidator::parse_memory(const Glib::ustring& contents) {
  xmlRelaxNGParserCtxtPtr context =
      xmlRelaxNGNewMemParserCtxt(contents.c_str(), contents.bytes());
  parse_context(context);
  schema_text_ = contents;
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
void RelaxNGValidator::release_underlying() {
  if (valid_context_) {
    xmlRelaxNGFreeValidCtxt(valid_context_);
    valid_context_ = 0;
  }

  if (schema_) {
    xmlRelaxNGFree(schema_);
    schema_ = 0;
  }
}

// - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - -
bool RelaxNGValidator::Validate(const xmlpp::Document* doc) {
  if (!doc) {
    throw ValidationError("Document pointer cannot be 0");
  }

  if (!schema_) {
    throw ValidationError("Must have a schema to validate document");
  }

  // A context is required at this stage only
  if (!valid_context_) {
    valid_context_ = xmlRelaxNGNewValidCtxt(schema_);
  }

  if (!valid_context_) {
    throw ValidationError("Couldn't create validating context");
  }

  ValidationFailure failure;
  xmlRelaxNGSetValidStructuredErrors(valid_context_, [](void* context, auto* error) {
    auto& failure = *static_cast<ValidationFailure*>(context);
    auto node = static_cast<xmlNodePtr>(error->node);
    // libxml2 may follow a leaf failure with cascading errors on its parents.
    if (failure.message.empty() ||
        (node && !xmlChildElementCount(node) &&
         (!failure.node || xmlChildElementCount(failure.node)))) {
      failure.node = node;
      failure.message = error->message ? error->message : "";
    }
  }, &failure);
  int res = xmlRelaxNGValidateDoc(valid_context_, (xmlDocPtr)doc->cobj());
  xmlRelaxNGSetValidStructuredErrors(valid_context_, nullptr, nullptr);

  if (res != 0) {
    throw ValidationError(failure.Describe(schema_text_));
  }

  return res;
}

}  // namespace cyclus
