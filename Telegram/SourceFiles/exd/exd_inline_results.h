#pragma once

namespace Ui {
class InputField;
} // namespace Ui

namespace Exd::InlineResults {

[[nodiscard]] std::optional<QString> Ghost(not_null<Ui::InputField*> field);
[[nodiscard]] bool Insert(not_null<Ui::InputField*> field, int &size);
void Complete(not_null<Ui::InputField*> field);
[[nodiscard]] rpl::producer<> Updates();
[[nodiscard]] std::vector<QString> CurrencyCodes();

} // namespace Exd::InlineResults
