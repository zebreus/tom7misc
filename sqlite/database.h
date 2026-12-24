
#ifndef _DATABASE_H
#define _DATABASE_H

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Simplified SQL-like database.
// The interface is thread safe.
struct Database {
  virtual ~Database();

  static std::unique_ptr<Database> Open(std::string_view filename);


  enum class ColType {
    INT,
    FLOAT,
    BLOB,
    STRING,
    SQL_NULL,
  };

  struct Row {
    virtual ~Row();

    // The number of columns.
    virtual int Width() const = 0;
    virtual const std::vector<ColType> &Types() const = 0;

    // These accessors may abort if the type is not correct.
    virtual int64_t GetInt(int idx) = 0;
    virtual std::string GetString(int idx) = 0;
    virtual double GetFloat(int idx) = 0;
    virtual std::vector<uint8_t> GetBlob(int idx) = 0;
    // For uniformity, but this function either aborts or does
    // nothing.
    virtual void GetNull(int idx) = 0;

    // These return nullopt if the value does not have the
    // specified type (for example because it is SQL_NULL).
    // idx must be in range.
    virtual std::optional<int64_t> GetIntOpt(int idx) = 0;
    virtual std::optional<std::string> GetStringOpt(int idx) = 0;
    virtual std::optional<double> GetFloatOpt(int idx) = 0;
    virtual std::optional<std::vector<uint8_t>> GetBlobOpt(int idx) = 0;

   protected:
    Row();
  };

  struct Query {
    virtual ~Query();

    // This will return nullptr when the end of the dataset is
    // reached. Lifetime:
    //  The query must outlive the row.
    //  The row must be destroyed before advancing to the next row.
    virtual std::unique_ptr<Row> NextRow() = 0;

    // Run and discard the remaining rows.
    virtual void Exhaust() = 0;

   protected:
    Query();
  };

  // Note that the query may not take effect on the database until
  // the query object is destroyed! You can explicitly call Exhaust
  // if you want.
  virtual std::unique_ptr<Query> ExecuteString(std::string_view q) = 0;
  // Usually for debugging. Unspecified output format.
  virtual void ExecuteAndPrint(std::string_view q) = 0;

  // Same, but outputting synchronously to a vector of lines.
  virtual std::vector<std::string> ExecuteToLines(std::string_view q) = 0;

 protected:
  Database();
};

#endif
