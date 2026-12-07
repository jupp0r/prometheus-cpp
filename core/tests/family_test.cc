#include "prometheus/family.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <memory>

#include "prometheus/client_metric.h"
#include "prometheus/counter.h"
#include "prometheus/histogram.h"
#include "prometheus/labels.h"
#include "prometheus/summary.h"

namespace prometheus {
namespace {

TEST(FamilyTest, labels) {
  auto const_label = ClientMetric::Label{"component", "test"};
  auto dynamic_label = ClientMetric::Label{"status", "200"};

  Family<Counter> family{"total_requests",
                         "Counts all requests",
                         {{const_label.name, const_label.value}}};
  family.Add({{dynamic_label.name, dynamic_label.value}});
  auto collected = family.Collect();
  ASSERT_GE(collected.size(), 1U);
  ASSERT_GE(collected.at(0).metric.size(), 1U);
  EXPECT_THAT(collected.at(0).metric.at(0).label,
              ::testing::ElementsAre(const_label, dynamic_label));
}

TEST(FamilyTest, reject_same_label_keys) {
  auto labels = Labels{{"component", "test"}};

  Family<Counter> family{"total_requests", "Counts all requests", labels};
  EXPECT_ANY_THROW(family.Add(labels));
}

TEST(FamilyTest, counter_value) {
  Family<Counter> family{"total_requests", "Counts all requests", {}};
  auto& counter = family.Add({});
  counter.Increment();
  auto collected = family.Collect();
  ASSERT_GE(collected.size(), 1U);
  ASSERT_GE(collected[0].metric.size(), 1U);
  EXPECT_EQ(1, collected[0].metric.at(0).counter.value);
}

TEST(FamilyTest, remove) {
  Family<Counter> family{"total_requests", "Counts all requests", {}};
  auto& counter1 = family.Add({{"name", "counter1"}});
  family.Add({{"name", "counter2"}});
  family.Remove(&counter1);
  auto collected = family.Collect();
  ASSERT_GE(collected.size(), 1U);
  EXPECT_EQ(collected[0].metric.size(), 1U);
}

TEST(FamilyTest, removeUnknownMetricMustNotCrash) {
  Family<Counter> family{"total_requests", "Counts all requests", {}};
  family.Remove(nullptr);
}

TEST(FamilyTest, Histogram) {
  Family<Histogram> family{"request_latency", "Latency Histogram", {}};
  auto& histogram1 = family.Add({{"name", "histogram1"}},
                                Histogram::BucketBoundaries{0, 1, 2});
  histogram1.Observe(0);
  auto collected = family.Collect();
  ASSERT_EQ(collected.size(), 1U);
  ASSERT_GE(collected[0].metric.size(), 1U);
  EXPECT_EQ(1U, collected[0].metric.at(0).histogram.sample_count);
}

TEST(FamilyTest, add_twice) {
  Family<Counter> family{"total_requests", "Counts all requests", {}};
  auto& counter = family.Add({{"name", "counter1"}});
  auto& counter1 = family.Add({{"name", "counter1"}});
  ASSERT_EQ(&counter, &counter1);
}

TEST(FamilyTest, throw_on_invalid_metric_name) {
  auto create_family_with_invalid_name = []() {
    return std::make_unique<Family<Counter>>("", "empty name", Labels{});
  };
  EXPECT_ANY_THROW(create_family_with_invalid_name());
}

TEST(FamilyTest, throw_on_invalid_constant_label_name) {
  auto create_family_with_invalid_labels = []() {
    return std::make_unique<Family<Counter>>("total_requests",
                                             "Counts all requests",
                                             Labels{{"__inavlid", "counter1"}});
  };
  EXPECT_ANY_THROW(create_family_with_invalid_labels());
}

TEST(FamilyTest, should_throw_on_invalid_labels) {
  Family<Counter> family{"total_requests", "Counts all requests", {}};
  auto add_metric_with_invalid_label_name = [&family]() {
    family.Add({{"__invalid", "counter1"}});
  };
  EXPECT_ANY_THROW(add_metric_with_invalid_label_name());
}

TEST(FamilyTest, should_not_collect_empty_metrics) {
  Family<Counter> family{"total_requests", "Counts all requests", {}};
  auto collected = family.Collect();
  EXPECT_TRUE(collected.empty());
}

TEST(FamilyTest, query_family_if_metric_already_exists) {
  Family<Counter> family{"total_requests", "Counts all requests", {}};
  family.Add({{"name", "counter1"}});
  EXPECT_TRUE(family.Has({{"name", "counter1"}}));
  EXPECT_FALSE(family.Has({{"name", "counter2"}}));
}

TEST(FamilyTest, reject_histogram_with_constant_le_label) {
  auto labels = Labels{{"le", "test"}};
  EXPECT_ANY_THROW(std::make_unique<Family<Histogram>>("name", "help", labels));
}

TEST(FamilyTest, reject_histogram_with_le_label) {
  Family<Histogram> family{"name", "help", {}};
  auto labels = Labels{{"le", "test"}};
  EXPECT_ANY_THROW(family.Add(labels, Histogram::BucketBoundaries{0, 1, 2}));
}

TEST(FamilyTest, reject_summary_with_constant_quantile_label) {
  auto labels = Labels{{"quantile", "test"}};
  EXPECT_ANY_THROW(std::make_unique<Family<Summary>>("name", "help", labels));
}

TEST(FamilyTest, reject_summary_with_quantile_label) {
  Family<Summary> family{"name", "help", {}};
  auto labels = Labels{{"quantile", "test"}};
  auto quantiles = Summary::Quantiles{{0.5, 0.05}};
  EXPECT_ANY_THROW(family.Add(labels, quantiles));
}

TEST(FamilyTest, max_series_returns_overflow_metric_when_reached) {
  Family<Counter> family{"total_requests", "Counts all requests", {}};
  family.SetMaxSeries(2);

  auto& counter1 = family.Add({{"name", "counter1"}});
  auto& counter2 = family.Add({{"name", "counter2"}});
  auto& overflow1 = family.Add({{"name", "counter3"}});
  auto& overflow2 = family.Add({{"name", "counter4"}});

  EXPECT_NE(&counter1, &overflow1);
  EXPECT_NE(&counter2, &overflow1);
  EXPECT_EQ(&overflow1, &overflow2);
  EXPECT_TRUE(family.Has({{"overflow", "true"}}));
  EXPECT_FALSE(family.Has({{"name", "counter3"}}));
}

TEST(FamilyTest, max_series_keeps_existing_metrics_accessible) {
  Family<Counter> family{"total_requests", "Counts all requests", {}};
  family.SetMaxSeries(1);

  auto& counter1 = family.Add({{"name", "counter1"}});
  family.Add({{"name", "counter2"}});
  auto& counter1Again = family.Add({{"name", "counter1"}});

  EXPECT_EQ(&counter1, &counter1Again);
}

TEST(FamilyTest, max_series_overflow_counts_all_excess_label_sets) {
  Family<Counter> family{"total_requests", "Counts all requests", {}};
  family.SetMaxSeries(1);

  family.Add({{"name", "counter1"}}).Increment();
  family.Add({{"name", "counter2"}}).Increment();
  family.Add({{"name", "counter3"}}).Increment();

  auto collected = family.Collect();
  ASSERT_EQ(collected.size(), 1U);
  EXPECT_EQ(collected[0].metric.size(), 2U);

  const auto overflow_label = ClientMetric::Label{"overflow", "true"};
  auto overflow_value = 0.0;
  for (auto& metric : collected[0].metric) {
    if (!metric.label.empty() && metric.label.front() == overflow_label) {
      overflow_value = metric.counter.value;
    }
  }
  EXPECT_EQ(2, overflow_value);
}

TEST(FamilyTest, max_series_overflow_metric_can_be_removed_and_recreated) {
  Family<Counter> family{"total_requests", "Counts all requests", {}};
  family.SetMaxSeries(1);

  family.Add({{"name", "counter1"}});
  auto& overflow = family.Add({{"name", "counter2"}});
  family.Remove(&overflow);
  EXPECT_FALSE(family.Has({{"overflow", "true"}}));

  auto& recreated = family.Add({{"name", "counter3"}});
  EXPECT_TRUE(family.Has({{"overflow", "true"}}));
  recreated.Increment();
}

TEST(FamilyTest, max_series_zero_is_unlimited) {
  Family<Counter> family{"total_requests", "Counts all requests", {}};
  family.SetMaxSeries(0);

  for (int i = 0; i < 100; ++i) {
    family.Add({{"name", "counter" + std::to_string(i)}});
  }

  auto collected = family.Collect();
  ASSERT_EQ(collected.size(), 1U);
  EXPECT_EQ(collected[0].metric.size(), 100U);
  EXPECT_FALSE(family.Has({{"overflow", "true"}}));
}

TEST(FamilyTest, max_series_histogram_overflow) {
  Family<Histogram> family{"request_latency", "Latency Histogram", {}};
  family.SetMaxSeries(1);

  family.Add({{"name", "histogram1"}}, Histogram::BucketBoundaries{0, 1, 2});
  auto& overflow = family.Add({{"name", "histogram2"}},
                              Histogram::BucketBoundaries{0, 1, 2});
  overflow.Observe(0);

  EXPECT_TRUE(family.Has({{"overflow", "true"}}));
  EXPECT_FALSE(family.Has({{"name", "histogram2"}}));
}

TEST(FamilyTest, max_series_getters) {
  Family<Counter> family{"total_requests", "Counts all requests", {}};
  EXPECT_EQ(0U, family.GetMaxSeries());
  EXPECT_EQ(0U, Family<Counter>::GetDefaultMaxSeries());

  family.SetMaxSeries(5);
  EXPECT_EQ(5U, family.GetMaxSeries());
  EXPECT_EQ(0U, Family<Counter>::GetDefaultMaxSeries());
}

TEST(FamilyTest, default_max_series_applies_to_new_families) {
  Family<Counter>::SetDefaultMaxSeries(1);
  EXPECT_EQ(1U, Family<Counter>::GetDefaultMaxSeries());
  Family<Counter> family{"total_requests", "Counts all requests", {}};
  Family<Counter>::SetDefaultMaxSeries(0);

  EXPECT_EQ(1U, family.GetMaxSeries());

  family.Add({{"name", "counter1"}});
  family.Add({{"name", "counter2"}});

  EXPECT_TRUE(family.Has({{"overflow", "true"}}));

  Family<Counter> unlimited{"other_total", "Unlimited", {}};
  EXPECT_EQ(0U, unlimited.GetMaxSeries());
  unlimited.Add({{"name", "counter1"}});
  unlimited.Add({{"name", "counter2"}});
  EXPECT_FALSE(unlimited.Has({{"overflow", "true"}}));
}

}  // namespace
}  // namespace prometheus
