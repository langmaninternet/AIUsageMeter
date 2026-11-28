# Microsoft Store identity

Values assigned by Microsoft Partner Center to the AIUsageMeter product.

> ⚠️ **Not reserved yet.** The product name is not final ([docs/01-overview.md](../../docs/01-overview.md#product-name)). Until a human reserves the name in Partner Center, `Identity Name` below and in `Package.appxmanifest` is a placeholder and the Store will reject the package. After reserving: fill every row from Partner Center → *Product identity*, copy `Identity Name` / `Publisher` / `PublisherDisplayName` into `Package.appxmanifest`, and give the Store ID to the agent so it can update the Store Release Manager mapping ([docs/08-store-release.md](../../docs/08-store-release.md#first-release-checklist)).

| Field | Value |
|---|---|
| Package/Identity/Name | `langman.AIUsageMeter` ⚠️ placeholder |
| Package/Identity/Publisher | `CN=C7CE4038-C164-4EC3-8D46-61118887F576` (publisher account `langman`, same as the developer's other Store apps) |
| Package/Properties/PublisherDisplayName | `langman` |
| Package Family Name (PFN) | — (after reservation) |
| Package SID | — (after reservation) |
| Store ID | — (after reservation) |
| Store deep link | Available after the product is live |
| Web Store URL | Available after the product is live |

Only `Identity Name`, `Publisher` and `PublisherDisplayName` go into `Package.appxmanifest`. PFN and Package SID are derived by Windows from the package identity; the Store ID is Partner Center metadata, not a manifest attribute.

The Microsoft Store accepts only package versions `Major.Minor.Build.0` (last part must be `0`, Major ≥ 1).
