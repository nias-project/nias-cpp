#ifndef NIAS_CPP_ALGORITHMS_GRAM_SCHMIDT_H
#define NIAS_CPP_ALGORITHMS_GRAM_SCHMIDT_H

#include <limits>
#include <memory>
#include <vector>

#include <nias_cpp/checked_integer_cast.h>
#include <nias_cpp/concepts.h>
#include <nias_cpp/inner_products/euclidean.h>
#include <nias_cpp/interfaces/inner_products.h>
#include <nias_cpp/interfaces/vectorarray.h>
#include <nias_cpp/interpreter.h>
#include <nias_cpp/type_traits.h>
#include <nias_cpp/vector/traits.h>
#include <nias_cpp/vectorarray/list.h>
#include <pybind11/cast.h>
#include <pybind11/pybind11.h>
#include <pybind11/pytypes.h>

namespace nias
{


/**
 * \brief Gram-Schmidt orthogonalization via Python
 *
 * Performs Gram-Schmidt orthogonalization on a ListVectorArray by calling the
 * Gram-Schmidt orthogonalization algorithm from the NiAS Python module. The
 * resulting orthogonalized vectors are stored in a new ListVectorArray, the
 * original array is not modified.
 *
 * \returns A new ListVectorArray containing the orthogonalized vectors.
 */
template <class VectorType, class... Args>
    requires nias::wrappable_vector<VectorType>
std::shared_ptr<ListVectorArray<VectorType>> gram_schmidt(
    const ListVectorArray<VectorType>& vec_array,
    const InnerProductInterface<typename VectorWrapperTraits<VectorType>::ScalarType>& inner_product =
        EuclideanInnerProduct<typename VectorWrapperTraits<VectorType>::ScalarType>(),
    Args&&... additional_python_args)
{
    ensure_interpreter_and_venv_are_active();

    // import nias_cpp_bindings module
    namespace py = pybind11;
    const py::module_ nias_cpp_module = py::module::import("nias_cpp_bindings");

    // get the classes we need from the Python nias module
    const py::module_ nias_cpp_vectorarray = py::module::import("nias.bindings.nias_cpp.vectorarray");
    const auto NiasVecArrayImpl = nias_cpp_vectorarray.attr("NiasCppVectorArrayImpl");
    const auto NiasVecArray = nias_cpp_vectorarray.attr("NiasCppVectorArray");
    const auto NiasInnerProductWrapper =
        py::module::import("nias.bindings.nias_cpp.product").attr("NiasCppInnerProduct");
    const auto NiasGramSchmidt = py::module::import("nias.linalg.gram_schmidt").attr("gram_schmidt");

    // create a Python VectorArray
    using namespace pybind11::literals;  // for the _a literal
    using F = VectorWrapperTraits<VectorType>::ScalarType;
    const VectorArrayInterface<F>& vec_array_ref = vec_array;
    const auto py_vec_array = py::cast(vec_array_ref, py::return_value_policy::reference);
    const auto nias_vec_array = NiasVecArray("impl"_a = NiasVecArrayImpl(py_vec_array));

    // execute the Python gram_schmidt function
    const auto py_inner_product = py::cast(inner_product, py::return_value_policy::reference);
    const py::object result = NiasGramSchmidt(nias_vec_array, NiasInnerProductWrapper(py_inner_product),
                                              "copy"_a = true, std::forward<Args>(additional_python_args)...);

    const auto ret = result.attr("impl").attr("impl").cast<std::shared_ptr<VectorArrayInterface<F>>>();
    return std::dynamic_pointer_cast<ListVectorArray<VectorType>>(ret);
}

/**
 * \brief Gram-Schmidt orthogonalization via Python (in-place)
 *
 * Performs Gram-Schmidt orthogonalization on a ListVectorArray by calling the
 * Gram-Schmidt orthogonalization algorithm from the NiAS Python module. Directly
 * modifies the input ListVectorArray in-place.
 */
template <class VectorType, class... Args>
    requires nias::wrappable_vector<VectorType>
void gram_schmidt_in_place(
    ListVectorArray<VectorType>& vec_array,
    const InnerProductInterface<typename VectorWrapperTraits<VectorType>::ScalarType>& inner_product =
        EuclideanInnerProduct<typename VectorWrapperTraits<VectorType>::ScalarType>(),
    Args&&... additional_python_args)
{
    ensure_interpreter_and_venv_are_active();

    // import nias_cpp module
    namespace py = pybind11;
    const py::module_ nias_cpp_module = py::module::import("nias_cpp_bindings");

    // get the classes we need from the Python nias module
    const py::module_ nias_cpp_vectorarray = py::module::import("nias.bindings.nias_cpp.vectorarray");
    const auto NiasVecArrayImpl = nias_cpp_vectorarray.attr("NiasCppVectorArrayImpl");
    const auto NiasVecArray = nias_cpp_vectorarray.attr("NiasCppVectorArray");
    const auto NiasCppInnerProduct =
        py::module::import("nias.bindings.nias_cpp.product").attr("NiasCppInnerProduct");
    const auto NiasGramSchmidt = py::module::import("nias.linalg.gram_schmidt").attr("gram_schmidt");

    // create a Python VectorArray
    using namespace pybind11::literals;  // for the _a literal
    using F = VectorWrapperTraits<VectorType>::ScalarType;
    // vec_array_ref, py_vec_array and nias_vec_array can be declared as const on the C++ side but that is misleading
    // because the array will be modified on the Python side, so we just silence the clang-tidy complaint here
    // NOLINTBEGIN(misc-const-correctness)
    VectorArrayInterface<F>& vec_array_ref = vec_array;
    auto py_vec_array = py::cast(vec_array_ref, py::return_value_policy::reference);
    auto nias_vec_array = NiasVecArray("impl"_a = NiasVecArrayImpl(py_vec_array));
    // NOLINTEND(misc-const-correctness)

    // execute the Python gram_schmidt function
    const auto py_inner_product = py::cast(inner_product, py::return_value_policy::reference);
    NiasGramSchmidt(nias_vec_array, NiasCppInnerProduct(py_inner_product), "copy"_a = false,
                    std::forward<Args>(additional_python_args)...);
}

/**
 * \brief Simple C++ implementation of the Gram-Schmidt orthogonalization algorithm
 */
template <floating_point_or_complex F>
void gram_schmidt_cpp(VectorArrayInterface<F>& vec_array,
                      const InnerProductInterface<F>& inner_product = EuclideanInnerProduct<F>())
{
    constexpr F atol = std::numeric_limits<F>::epsilon() * F(10);
    std::vector<bool> remove(as_size_t(vec_array.size()), false);
    for (ssize_t i = 0; i < vec_array.size(); ++i)
    {
        for (ssize_t j = 0; j < i; j++)
        {
            if (remove.at(as_size_t(j)))
            {
                continue;
            }
            F projection = inner_product.apply_pairwise(vec_array, vec_array, {i}, {j}).at(0) /
                           inner_product.apply_pairwise(vec_array, vec_array, {j}, {j}).at(0);
            vec_array.axpy(-projection, vec_array, {i}, {j});
        }
        const auto norm2 = inner_product.apply_pairwise(vec_array, vec_array, {i}, {i}).at(0);
        if (norm2 < atol)
        {
            remove.at(as_size_t(i)) = true;
        }
        else
        {
            vec_array.scal(F(1.) / std::sqrt(norm2), {i});
        }
    }
    std::vector<ssize_t> indices_to_remove;
    for (ssize_t i = 0; i < vec_array.size(); ++i)
    {
        if (remove.at(as_size_t(i)))
        {
            indices_to_remove.push_back(i);
        }
    }
    vec_array.delete_vectors(indices_to_remove);
}


}  // namespace nias

#endif  // NIAS_CPP_ALGORITHMS_GRAM_SCHMIDT_H
