#include <concepts>
#include <cstddef>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include <boost/ut.hpp>
#include <nias_cpp/checked_integer_cast.h>
#include <nias_cpp/concepts.h>
#include <nias_cpp/exceptions.h>
#include <nias_cpp/indices.h>
#include <nias_cpp/interfaces/vector.h>
#include <nias_cpp/interfaces/vectorarray.h>
#include <nias_cpp/interpreter.h>
#include <nias_cpp/type_traits.h>
#include <nias_cpp/vector/dynamic.h>
#include <nias_cpp/vector/stl.h>
#include <nias_cpp/vectorarray/list.h>

#include "common.h"

namespace
{
template <class VectorType, floating_point_or_complex F>
void check_random_vector_access(const VectorArrayInterface<F>& vec_array)
{
    using namespace boost::ut::bdd;

    given("A ListVectorArray v containing DynamicVectors") = [&]
    {
        const auto& vec_array_as_list = dynamic_cast<const ListVectorArray<VectorType>&>(vec_array);
        auto mut_vec_array = vec_array.copy();
        auto& mut_vec_array_as_list = dynamic_cast<ListVectorArray<VectorType>&>(*mut_vec_array);

        when("Accessing vectors by index") = [&]
        {
            then("const access as VectorInterface using the vector method works as expected") = [&]
            {
                for (ssize_t i = 0; i < vec_array.size(); ++i)
                {
                    const auto& vec = vec_array.vector(i);
                    expect(constant<std::is_same_v<decltype(vec), const VectorInterface<F>&>>);
                    expect(exactly_equal(vec, vec_array_as_list.vectors().at(as_size_t(i))));
                }
            };

            then("mutable access as VectorInterface using the vector method works as expected") = [&]
            {
                for (ssize_t i = 0; i < vec_array.size(); ++i)
                {
                    auto& mut_vec = mut_vec_array->vector(i);
                    expect(constant<std::is_same_v<decltype(mut_vec), VectorInterface<F>&>>);
                    mut_vec.scal(F(2));
                    for (ssize_t j = 0; j < vec_array.dim(); ++j)
                    {
                        expect(exactly_equal(mut_vec.at(j),
                                             vec_array_as_list.vectors().at(as_size_t(i)).at(j) * 2));
                        expect(exactly_equal(mut_vec_array_as_list.vectors().at(as_size_t(i)).at(j),
                                             vec_array_as_list.vectors().at(as_size_t(i)).at(j) * 2));
                    }
                }
            };

            then("const access as VectorType using the unwrapped_vector method works as expected") = [&]
            {
                for (ssize_t i = 0; i < vec_array.size(); ++i)
                {
                    const auto& vec_as_underlying_vec = vec_array.template unwrapped_vector<VectorType>(i);
                    expect(constant<std::is_same_v<decltype(vec_as_underlying_vec), const VectorType&>>);
                    expect(exactly_equal(vec_as_underlying_vec,
                                         vec_array_as_list.vectors().at(as_size_t(i)).backend()));
                }
            };

            using IndexType = std::conditional_t<derived_from_vector_interface<VectorType>, ssize_t, size_t>;
            then("mutable access as VectorType using the unwrapped_vector method works as expected") = [&]
            {
                for (ssize_t i = 0; i < vec_array.size(); ++i)
                {
                    auto& mut_vec_as_underlying_vec = mut_vec_array->template unwrapped_vector<VectorType>(i);
                    expect(constant<std::is_same_v<decltype(mut_vec_as_underlying_vec), VectorType&>>);
                    for (ssize_t j = 0; j < vec_array.dim(); ++j)
                    {
                        mut_vec_as_underlying_vec.at(checked_integer_cast<IndexType>(j)) *= F(2);
                        expect(exactly_equal(mut_vec_as_underlying_vec.at(checked_integer_cast<IndexType>(j)),
                                             vec_array_as_list.vectors().at(as_size_t(i)).at(j) * 4));
                        expect(exactly_equal(mut_vec_array_as_list.vectors().at(as_size_t(i)).at(j),
                                             vec_array_as_list.vectors().at(as_size_t(i)).at(j) * 4));
                    }
                }
            };
        };
    };
}
}  // namespace

int main()
{
    using namespace nias;
    using namespace boost::ut;
    using namespace boost::ut::bdd;

    ensure_interpreter_and_venv_are_active();

    "Indexed views check selections and positions"_test = []
    {
        const auto array = TestVectorArrayFactory<ListVectorArray<std::vector<double>>>::iota(2, 1);
        const auto& read_only = std::as_const(*array);
        const auto last = read_only[Indices{-1}];
        expect(last.get(0, 0) == read_only.get(1, 0));
        for (const ssize_t position : {-1, 1})
        {
            expect(throws<InvalidIndexError>(
                [&]
                {
                    static_cast<void>(last.get(position, 0));
                }));
        }
        expect(throws<InvalidIndexError>(
            [&]
            {
                static_cast<void>((*array)[Indices{2}]);
            }));
        expect(throws<InvalidIndexError>(
            [&]
            {
                static_cast<void>(read_only[Indices{-3}]);
            }));
    };

    "F ="_test = []<std::floating_point F>
    {
        "V ="_test = []<class VectorType>
        {
            using VecArray = ListVectorArray<VectorType>;
            using VecArrayFactory = TestVectorArrayFactory<VecArray>;

            for (ssize_t size : {0, 1, 3})
            {
                for (ssize_t dim : {0, 1, 3})
                {
                    test(std::format("{}x{} ListVectorArray<{}>", size, dim,
                                     reflection::type_name<VectorType>())) = [size, dim]
                    {
                        // TODO: Properly test constructors
                        test("Construction") = [=]
                        {
                            const auto vec_array = VecArrayFactory::iota(size, dim);
                            expect(vec_array->size() == size);
                            expect(vec_array->dim() == dim);
                        };

                        const auto v = VecArrayFactory::iota(size, dim);
                        scenario("Copying") = [&]
                        {
                            check_copy(*v, size, dim);
                        };

                        scenario("append") = [&]
                        {
                            check_append<VecArray>(*v, size, dim);
                        };

                        scenario("scal") = [&]
                        {
                            check_scal(*v, size, dim);
                        };

                        scenario("axpy") = [&]
                        {
                            check_axpy<VecArray>(*v, size, dim);
                        };

                        scenario("random vector access") = [&]
                        {
                            check_random_vector_access<VectorType>(*v);
                        };
                    };
                }
            }
        } | std::tuple<std::vector<F>, DynamicVector<F>>{};
    } | std::tuple<float, double>{};

    return 0;
}
