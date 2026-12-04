#include "AST.h"

namespace algo {

TypePtr Type::get(TypeKind k) {
    // Scalar types are shared singletons.
    static TypePtr cache[] = {
        std::make_shared<Type>(TypeKind::Integer), std::make_shared<Type>(TypeKind::Real),
        std::make_shared<Type>(TypeKind::Boolean), std::make_shared<Type>(TypeKind::Char),
        std::make_shared<Type>(TypeKind::String),  nullptr,
        std::make_shared<Type>(TypeKind::Void),    std::make_shared<Type>(TypeKind::Error)};
    return cache[static_cast<int>(k)];
}

TypePtr Type::array(long long lo, long long hi, TypePtr elem) {
    auto t = std::make_shared<Type>(TypeKind::Array);
    t->lo = lo;
    t->hi = hi;
    t->elem = std::move(elem);
    return t;
}

std::string Type::str() const {
    switch (kind) {
        case TypeKind::Integer: return "Entier";
        case TypeKind::Real: return "Réel";
        case TypeKind::Boolean: return "Booléen";
        case TypeKind::Char: return "Caractère";
        case TypeKind::String: return "Chaîne";
        case TypeKind::Void: return "(aucun)";
        case TypeKind::Error: return "(erreur)";
        case TypeKind::Array:
            return "Tableau[" + std::to_string(lo) + ".." + std::to_string(hi) + "] de " +
                   elem->str();
    }
    return "?";
}

bool sameType(const Type& a, const Type& b) {
    if (a.kind != b.kind) return false;
    if (a.kind != TypeKind::Array) return true;
    return a.lo == b.lo && a.hi == b.hi && sameType(*a.elem, *b.elem);
}

} // namespace algo
